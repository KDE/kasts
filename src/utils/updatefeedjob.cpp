/**
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "updatefeedjob.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDomElement>
#include <QHash>
#include <QList>
#include <QLoggingCategory>
#include <QMultiHash>
#include <QMultiMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QTextDocumentFragment>
#include <QTimer>

#include <KLocalizedString>
#include <ThreadWeaver/Thread>

#include "database.h"
#include "datatypes.h"
#include "fetcher.h"
#include "fetchfeedsjob.h"
#include "objectslogging.h"
#include "settingsmanager.h"
#include "storagemanager.h"
#include "updaterlogging.h"

using namespace ThreadWeaver;
using namespace DataTypes;

UpdateFeedJob::UpdateFeedJob(const qint64 feeduid, const bool force, QObject *parent)
    : QObject(parent)
    , m_feeduid(feeduid)
    , m_force(force)
    , m_writeToDatabase(true)
{
    // connect to signals in Fetcher such that GUI can pick up the changes
    connect(this, &UpdateFeedJob::feedDetailsUpdated, &Fetcher::instance(), &Fetcher::feedDetailsUpdated);
    connect(this, &UpdateFeedJob::feedUpdated, &Fetcher::instance(), &Fetcher::feedUpdated);
    connect(this, &UpdateFeedJob::entriesAdded, &Fetcher::instance(), &Fetcher::entriesAdded);
    connect(this, &UpdateFeedJob::entriesUpdated, &Fetcher::instance(), &Fetcher::entriesUpdated);
    connect(this, &UpdateFeedJob::error, &Fetcher::instance(), &Fetcher::error);

    qCDebug(kastsObjects) << "UpdateFeedJob constructed from feeduid" << m_feeduid << this;
}

UpdateFeedJob::UpdateFeedJob(const QString &url, QObject *parent)
    : QObject(parent)
    , m_feeduid(0)
    , m_url(url)
    , m_writeToDatabase(false)
{
    // connect to signals in Fetcher such that GUI can pick up the changes
    connect(this, &UpdateFeedJob::error, &Fetcher::instance(), &Fetcher::error);

    qCDebug(kastsObjects) << "UpdateFeedJob constructed from url" << m_url << this;
}

UpdateFeedJob::~UpdateFeedJob()
{
    qCDebug(kastsObjects) << "UpdateFeedJob destructed" << m_feeduid << m_url << this;
}

void UpdateFeedJob::run(JobPointer, Thread *)
{
    if (m_abort) {
        Q_EMIT finished();
        return;
    }

    DataTypes::FeedUpdateDetails updatedFeed;
    QByteArray data;

    m_dbConnectionName = (m_feeduid > 0) ? QString::number(m_feeduid) : m_url;
    Database::openDatabase(m_dbConnectionName);

    // if we are dealing with a feed that's already been added to the database
    if (m_feeduid > 0) {
        bool continueProcessFeed = true;

        // First get the current data from the DB, we'll check the lastHash to decide
        // whether we actually have to update the feed or can simply skip it
        QSqlQuery query(QSqlDatabase::database(m_dbConnectionName));
        query.prepare(QStringLiteral("SELECT url, lastHash FROM Feeds WHERE feeduid=:feeduid;"));
        query.bindValue(QStringLiteral(":feeduid"), m_feeduid);
        if (!dbExecute(query)) {
            qCDebug(kastsUpdater) << "No feed found with feeduid" << m_feeduid;
            continueProcessFeed = false;
        }
        QString lastHash;
        if (query.next()) {
            DataTypes::FeedUpdateDetails feedDetail;
            m_url = query.value(QStringLiteral("url")).toString();
            lastHash = query.value(QStringLiteral("lastHash")).toString();
        } else {
            continueProcessFeed = false;
        }
        // the next query.finish() is very important because otherwise it could
        // block the database for writing on subsequent transactions!
        query.finish();

        if (continueProcessFeed && downloadFeed(data)) {
            // check if the feed has been really been updated by checking if
            // the hash is still the same
            QString newHash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
            qCDebug(kastsUpdater) << "RSS hashes (old and new)" << m_feeduid << lastHash << newHash;

            if ((newHash != lastHash) || m_force) {
                // Now that we now we have to update everything, we continue retrieving the
                // old data from the database
                retrieveFromDB(updatedFeed);
                Syndication::DocumentSource document(data, m_url);
                Syndication::FeedPtr feed = Syndication::parserCollection()->parse(document, QStringLiteral("Atom"));
                processFeed(feed, updatedFeed, data);
            } else {
                qCDebug(kastsUpdater) << "same RSS feed hash as last time; skipping feed update for" << m_feeduid;
            }
        }
    } else { // we're dealing with a feed that has not been added to the DB
        if (downloadFeed(data)) {
            Syndication::DocumentSource document(data, m_url);
            Syndication::FeedPtr feed = Syndication::parserCollection()->parse(document, QStringLiteral("Atom"));
            processFeed(feed, updatedFeed, data);

            Q_EMIT feedDetailsRetrieved(m_url, updatedFeed);
        }
    }

    Database::closeDatabase(m_dbConnectionName);

    Q_EMIT finished();
}

bool UpdateFeedJob::downloadFeed(QByteArray &data)
{
    // we continue to retrieve the updated feed
    // note that this has to be done with an eventloop to do the network
    // request/reply in a blocking way since we're in a separate thread
    // managed by ThreadWeaver
    QEventLoop loop;
    NetworkAccessManager manager(NetworkAccessManager::RequestType::FeedUpdate);
    bool continueProcessFeed = true;

    QNetworkRequest request((QUrl(m_url)));
    NetworkAccessManager::setRequestType(request, NetworkAccessManager::RequestType::FeedUpdate);
    // make sure the request times out, otherwise the overall feed update
    // process can hang indefinitely
    request.setTransferTimeout();
    QNetworkReply *reply = manager.get(request);
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

    // HACK: if this object is parented by a FetchFeedsJob, then also connect
    // its "aborting" signal to the qnetworkreply; it's done this way because
    // we cannot connect signals to "this" inside a ThreadWeaver job
    FetchFeedsJob *fetchfeedjob = qobject_cast<FetchFeedsJob *>(parent());
    if (fetchfeedjob) {
        connect(fetchfeedjob, &FetchFeedsJob::aborting, reply, &QNetworkReply::abort);
    }

    qCDebug(kastsUpdater) << "Eventloop started for" << m_feeduid;
    loop.exec();
    qCDebug(kastsUpdater) << "Eventloop finished" << m_feeduid;

    qCDebug(kastsUpdater) << "got networkreply for" << reply;
    if (reply->error()) {
        if (!m_abort) {
            qCDebug(kastsUpdater) << "Error fetching feed" << reply->errorString();
            Q_EMIT error(
                ErrorLogModel::Type::FeedUpdate,
                i18nc("@info:status %1 is the podcast url, %2 is the error message", "Error retrieving podcast: %1; error: %2", m_url, reply->errorString()));
        } else {
            qCDebug(kastsUpdater) << "Aborted network reply to fetch feed" << m_feeduid;
        }
        continueProcessFeed = false;
    } else {
        data = reply->readAll();
    }
    delete reply;
    return continueProcessFeed;
}

bool UpdateFeedJob::retrieveFromDB(DataTypes::FeedUpdateDetails &updatedFeed)
{
    qCDebug(kastsUpdater) << "get old feed data from DB for" << m_feeduid;

    QSqlQuery query(QSqlDatabase::database(m_dbConnectionName));
    query.prepare(QStringLiteral("SELECT * FROM Feeds WHERE feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), m_feeduid);
    if (!dbExecute(query)) {
        qCDebug(kastsUpdater) << "No feed found with feeduid" << m_feeduid;
        return false;
    }
    if (query.next()) {
        DataTypes::FeedUpdateDetails feedDetail;
        updatedFeed.feeduid = query.value(QStringLiteral("feeduid")).toLongLong();
        updatedFeed.name = query.value(QStringLiteral("name")).toString();
        updatedFeed.url = query.value(QStringLiteral("url")).toString();
        updatedFeed.image = query.value(QStringLiteral("image")).toString();
        updatedFeed.link = query.value(QStringLiteral("link")).toString();
        updatedFeed.description = query.value(QStringLiteral("description")).toString();
        updatedFeed.subscribed = query.value(QStringLiteral("subscribed")).toLongLong();
        updatedFeed.lastUpdated = query.value(QStringLiteral("lastUpdated")).toLongLong();
        updatedFeed.isNew = query.value(QStringLiteral("new")).toBool();
        updatedFeed.dirname = query.value(QStringLiteral("dirname")).toString();
        updatedFeed.lastHash = query.value(QStringLiteral("lastHash")).toString();
        updatedFeed.filterType = query.value(QStringLiteral("filterType")).toInt();
        updatedFeed.sortType = query.value(QStringLiteral("sortType")).toInt();
        updatedFeed.state = RecordState::Unmodified;
        m_url = updatedFeed.url;

        // already set the content of all the "old" fields
        updatedFeed.oldName = updatedFeed.name;
        updatedFeed.oldUrl = updatedFeed.url;
        updatedFeed.oldImage = updatedFeed.image;
        updatedFeed.oldLink = updatedFeed.link;
        updatedFeed.oldDescription = updatedFeed.description;
        updatedFeed.oldLastUpdated = updatedFeed.lastUpdated;
        updatedFeed.oldDirname = updatedFeed.dirname;
        updatedFeed.oldLastHash = updatedFeed.lastHash;
    } else {
        return false;
    }
    query.finish();

    // retrieve feed authors
    query.prepare(QStringLiteral("SELECT name, email FROM FeedAuthors WHERE feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    dbExecute(query);
    while (query.next()) {
        AuthorUpdateDetails authorDetails;
        authorDetails.name = query.value(QStringLiteral("name")).toString();
        authorDetails.email = query.value(QStringLiteral("email")).toString();
        authorDetails.state = RecordState::Deleted; // will be reset to Unmodified if the author is found in the updated rss feed

        // already set the content of all the "old" fields
        authorDetails.oldEmail = authorDetails.email;

        updatedFeed.authors[authorDetails.name] = authorDetails;
    }
    query.finish();

    // Now that we have the feed details, we make vectors of the data that's
    // already in the database relating to this feed
    query.prepare(QStringLiteral("SELECT * FROM Entries WHERE feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    dbExecute(query);
    while (query.next()) {
        EntryUpdateDetails entryDetails;
        entryDetails.entryuid = query.value(QStringLiteral("entryuid")).toLongLong();
        entryDetails.feeduid = query.value(QStringLiteral("feeduid")).toLongLong();
        entryDetails.id = query.value(QStringLiteral("id")).toString();
        entryDetails.title = query.value(QStringLiteral("title")).toString();
        entryDetails.content = query.value(QStringLiteral("content")).toString();
        entryDetails.created = query.value(QStringLiteral("created")).toLongLong();
        entryDetails.updated = query.value(QStringLiteral("updated")).toLongLong();
        entryDetails.read = query.value(QStringLiteral("read")).toBool();
        entryDetails.isNew = query.value(QStringLiteral("new")).toBool();
        entryDetails.link = query.value(QStringLiteral("link")).toString();
        entryDetails.playPosition = query.value(QStringLiteral("playposition")).toLongLong();
        entryDetails.removed = query.value(QStringLiteral("removed")).toBool();
        entryDetails.image = query.value(QStringLiteral("image")).toString();
        entryDetails.state = RecordState::Deleted; // will be set to appropriate value if the entry is found in the updated rss feed

        // already set the content of all the "old" fields
        entryDetails.oldTitle = entryDetails.title;
        entryDetails.oldContent = entryDetails.content;
        entryDetails.oldCreated = entryDetails.created;
        entryDetails.oldUpdated = entryDetails.updated;
        entryDetails.oldLink = entryDetails.link;
        entryDetails.oldRemoved = entryDetails.removed;
        entryDetails.oldImage = entryDetails.image;

        updatedFeed.entries[entryDetails.id] = entryDetails;
    }
    query.finish();

    query.prepare(QStringLiteral("SELECT * FROM Enclosures JOIN Entries ON Entries.entryuid = Enclosures.entryuid WHERE Enclosures.feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    dbExecute(query);
    while (query.next()) {
        EnclosureUpdateDetails enclosureDetails;
        enclosureDetails.enclosureuid = query.value(QStringLiteral("enclosureuid")).toLongLong();
        QString id = query.value(QStringLiteral("id")).toString();
        enclosureDetails.duration = query.value(QStringLiteral("duration")).toLongLong();
        enclosureDetails.size = query.value(QStringLiteral("size")).toLongLong();
        enclosureDetails.type = query.value(QStringLiteral("type")).toString();
        enclosureDetails.url = query.value(QStringLiteral("url")).toString();
        enclosureDetails.downloaded = DataTypes::dbToStatus(query.value(QStringLiteral("downloaded")).toInt());
        enclosureDetails.state = RecordState::Deleted; // will be set to appropriate value if the enclosure is found in the updated rss feed

        // already set the content of all the "old" fields
        enclosureDetails.oldDuration = enclosureDetails.duration;
        enclosureDetails.oldSize = enclosureDetails.size;
        enclosureDetails.oldType = enclosureDetails.type;
        enclosureDetails.oldUrl = enclosureDetails.url;

        if (updatedFeed.entries.contains(id)) {
            updatedFeed.entries[id].enclosures[enclosureDetails.url] = enclosureDetails;
            updatedFeed.entries[id].hasEnclosure = true;
        }
    }
    query.finish();

    query.prepare(QStringLiteral("SELECT id, name, email FROM EntryAuthors JOIN Entries ON Entries.entryuid = EntryAuthors.entryuid WHERE feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    dbExecute(query);
    while (query.next()) {
        AuthorUpdateDetails authorDetails;
        QString id = query.value(QStringLiteral("id")).toString();
        authorDetails.name = query.value(QStringLiteral("name")).toString();
        authorDetails.email = query.value(QStringLiteral("email")).toString();
        authorDetails.state = RecordState::Deleted; // will be set to appropriate value if the author is found in the updated rss feed

        // already set the content of all the "old" fields
        authorDetails.oldEmail = authorDetails.email;

        if (updatedFeed.entries.contains(id)) {
            updatedFeed.entries[id].authors[authorDetails.name] = authorDetails;
        }
    }
    query.finish();

    query.prepare(QStringLiteral("SELECT * FROM Chapters JOIN Entries ON Entries.entryuid = Chapters.entryuid WHERE feeduid=:feeduid;"));
    query.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    dbExecute(query);
    while (query.next()) {
        ChapterUpdateDetails chapterDetails;
        QString id = query.value(QStringLiteral("id")).toString();
        chapterDetails.start = query.value(QStringLiteral("start")).toLongLong();
        chapterDetails.title = query.value(QStringLiteral("title")).toString();
        chapterDetails.link = query.value(QStringLiteral("link")).toString();
        chapterDetails.image = query.value(QStringLiteral("image")).toString();
        chapterDetails.state = RecordState::Deleted; // will be set to appropriate value if the chapter is found in the updated rss feed

        // already set the content of all the "old" fields
        chapterDetails.oldTitle = chapterDetails.title;
        chapterDetails.oldLink = chapterDetails.link;
        chapterDetails.oldImage = chapterDetails.image;

        if (updatedFeed.entries.contains(id)) {
            updatedFeed.entries[id].chapters[chapterDetails.start] = chapterDetails;
        }
    }
    query.finish();

    return true;
}

void UpdateFeedJob::processFeed(const Syndication::FeedPtr feed, DataTypes::FeedUpdateDetails &updatedFeed, const QByteArray &data)
{
    qCDebug(kastsUpdater) << "start process feed" << feed;

    if (feed.isNull())
        return;

    // First check if this is a newly added feed and get current name and dirname
    if (updatedFeed.isNew) {
        qCDebug(kastsUpdater) << "New feed" << feed->title();
    }

    QDateTime current = QDateTime::currentDateTime();

    // TODO: We should probably update the URL to the one from the feed, but
    // this would require some refactoring since we also want to keep the
    // original URL with which the feed was added around.  This one could be
    // needed as an identifier to sync e.g. episode states.
    updatedFeed.url = m_url;
    updatedFeed.name = feed->title();
    updatedFeed.link = feed->link();
    updatedFeed.description = feed->description();
    updatedFeed.lastUpdated = current.toSecsSinceEpoch();
    updatedFeed.lastHash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());

    // Retrieve "other" fields; this will include the "itunes" tags
    QMultiMap<QString, QDomElement> otherItems = feed->additionalProperties();

    // First try the itunes tags, if not, fall back to regular image tag
    if (otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdimage")).hasAttribute(QStringLiteral("href"))) {
        updatedFeed.image = otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdimage")).attribute(QStringLiteral("href"));
    } else {
        updatedFeed.image = feed->image()->url();
    }

    if (updatedFeed.image.startsWith(QStringLiteral("/"))) {
        updatedFeed.image = QUrl(m_url).adjusted(QUrl::RemovePath).toString() + updatedFeed.image;
    }

    // if the title has changed, we need to rename the corresponding enclosure
    // download directory name and move the files, but only if it's an
    // existing feed
    // TODO: The rename should happen simultaneously with the write to the database rather than here
    if ((updatedFeed.feeduid > 0) && (updatedFeed.oldName != updatedFeed.name || updatedFeed.oldDirname.isEmpty() || updatedFeed.isNew)) {
        QString generatedDirname = generateFeedDirname(updatedFeed.name);
        if (generatedDirname != updatedFeed.dirname) {
            updatedFeed.dirname = generatedDirname;
            QString enclosurePath = StorageManager::enclosureDirPath();
            if (QDir(enclosurePath + updatedFeed.oldDirname).exists()) {
                QDir().rename(enclosurePath + updatedFeed.oldDirname, enclosurePath + updatedFeed.dirname);
            } else {
                QDir().mkpath(enclosurePath + updatedFeed.dirname);
            }
        }
    }

    // Process feed authors
    const bool authorsChanged = processFeedAuthors(feed->authors(), otherItems, updatedFeed);

    qCDebug(kastsUpdater) << "Updated feed details:" << feed->title();

    // check if any field has changed and only emit signal if there are changes
    bool hasFeedBeenUpdated = false;
    if (updatedFeed.name != updatedFeed.name || updatedFeed.link != updatedFeed.link || updatedFeed.image != updatedFeed.image
        || updatedFeed.description != updatedFeed.description || authorsChanged) {
        hasFeedBeenUpdated = true;
    } else {
        hasFeedBeenUpdated = false;
    }

    if (m_abort)
        return;

    // Now deal with the entries, enclosures, entry authors and chapter marks
    bool markUnreadOnNewFeed = !(SettingsManager::self()->markUnreadOnNewFeed() == 2); // retrieve this settings values once; will be reused in loop
    bool updatedEntries = false;
    const auto items = feed->items();
    for (const auto &entry : items) {
        if (m_abort)
            return;

        bool isNewEntry = processEntry(entry, updatedFeed, markUnreadOnNewFeed);
        updatedEntries = updatedEntries || isNewEntry;
    }

    if (m_writeToDatabase) {
        writeToDatabase(updatedFeed);

        if (hasFeedBeenUpdated) {
            Q_EMIT feedDetailsUpdated(updatedFeed.feeduid, updatedFeed.url);
        }

        if (updatedEntries || updatedFeed.isNew) {
            Q_EMIT feedUpdated(updatedFeed.feeduid);
        }
    }

    qCDebug(kastsUpdater) << "done processing feed" << feed;
}

bool UpdateFeedJob::processFeedAuthors(const QList<Syndication::PersonPtr> &authors,
                                       const QMultiMap<QString, QDomElement> &otherItems,
                                       DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool isNewOrModified = false;

    if (authors.count() > 0) {
        for (auto &author : authors) {
            const bool updateFeedAuthor = processFeedAuthor(author->name(), QLatin1String(""), updatedFeed);
            isNewOrModified = isNewOrModified || updateFeedAuthor;
        }
    } else {
        // Try to find itunes fields if plain author doesn't exist
        QString authorname, authoremail;
        // First try the "itunes:owner" tag, if that doesn't succeed, then try the "itunes:author" tag
        if (otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdowner")).hasChildNodes()) {
            QDomNodeList nodelist = otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdowner")).childNodes();
            for (int i = 0; i < nodelist.length(); i++) {
                if (nodelist.item(i).nodeName() == QStringLiteral("itunes:name")) {
                    authorname = nodelist.item(i).toElement().text();
                } else if (nodelist.item(i).nodeName() == QStringLiteral("itunes:email")) {
                    authoremail = nodelist.item(i).toElement().text();
                }
            }
        } else {
            authorname = otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdauthor")).text();
            // qCDebug(kastsUpdater) << "authorname" << authorname;
        }
        if (!authorname.isEmpty()) {
            const bool updateFeedAuthor = processFeedAuthor(authorname, authoremail, updatedFeed);
            isNewOrModified = isNewOrModified || updateFeedAuthor;
        }
    }
    return isNewOrModified;
}

bool UpdateFeedJob::processFeedAuthor(const QString &name, const QString &email, DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool isNewOrModified = false;

    // check against existing authors already in database
    if (updatedFeed.authors.contains(name)) {
        if (updatedFeed.authors[name].email != email) {
            isNewOrModified = true;
            updatedFeed.authors[name].email = email;
            updatedFeed.authors[name].state = RecordState::Modified;
            qCDebug(kastsUpdater) << "author details have been updated for feed:" << m_url << name;
        } else {
            updatedFeed.authors[name].state = RecordState::Unmodified;
            qCDebug(kastsUpdater) << "author details are unchanged:" << m_url << name;
        }
    } else {
        isNewOrModified = true;
        AuthorUpdateDetails authorDetails;
        authorDetails.name = name;
        authorDetails.email = email;
        authorDetails.state = RecordState::New;
        updatedFeed.authors[name] = authorDetails;
        qCDebug(kastsUpdater) << "this is a new author:" << m_url << name;
    }

    return isNewOrModified;
}

bool UpdateFeedJob::processEntry(const Syndication::ItemPtr &entry, DataTypes::FeedUpdateDetails &updatedFeed, bool markUnreadOnNewFeed)
{
    qCDebug(kastsUpdater) << "Processing" << entry->title();
    bool isNewOrModified = false;
    QString id = entry->id();

    if (updatedFeed.entries.contains(id)) {
        isNewOrModified = false;
        updatedFeed.entries[id].state = RecordState::Unmodified;
    } else {
        isNewOrModified = true;
    }

    // Retrieve "other" fields; this will include the "itunes" tags
    QMultiMap<QString, QDomElement> otherItems = entry->additionalProperties();

    // const auto uniqueKeys = otherItems.uniqueKeys();
    // for (const QString &key : uniqueKeys) {
    //     qCDebug(kastsUpdater) << "other elements";
    //     qCDebug(kastsUpdater) << key << otherItems.value(key).tagName();
    // }

    QString title = QTextDocumentFragment::fromHtml(entry->title()).toPlainText();
    int created = static_cast<int>(entry->datePublished());
    int updated = static_cast<int>(entry->dateUpdated());
    QString link = entry->link();
    bool hasEnclosure = (entry->enclosures().length() > 0);
    bool read = updatedFeed.isNew ? markUnreadOnNewFeed : false; // if new feed, then check settings
    bool isNew = !updatedFeed.isNew; // if new feed, then mark none as new
    QString content;
    QString image;

    // Take the longest text, either content or description
    if (entry->content().length() > entry->description().length()) {
        content = entry->content();
    } else {
        content = entry->description();
    }

    // Look for image in itunes tags
    if (otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdimage")).hasAttribute(QStringLiteral("href"))) {
        image = otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdimage")).attribute(QStringLiteral("href"));
    } else if (otherItems.contains(QStringLiteral("http://search.yahoo.com/mrss/thumbnail"))) {
        image = otherItems.value(QStringLiteral("http://search.yahoo.com/mrss/thumbnail")).attribute(QStringLiteral("url"));
    }
    if (image.startsWith(QStringLiteral("/"))) {
        image = QUrl(m_url).adjusted(QUrl::RemovePath).toString() + image;
    }
    // qCDebug(kastsUpdater) << "Entry image found" << image;

    // now we start updating the datastructure
    if (!isNewOrModified) {
        if ((title != updatedFeed.entries[id].title) || (content != updatedFeed.entries[id].content) || (created != updatedFeed.entries[id].created)
            || (updated != updatedFeed.entries[id].updated) || (link != updatedFeed.entries[id].link) || (hasEnclosure != updatedFeed.entries[id].hasEnclosure)
            || (image != updatedFeed.entries[id].image)) {
            isNewOrModified = true;
            updatedFeed.entries[id].title = title;
            updatedFeed.entries[id].content = content;
            updatedFeed.entries[id].created = created;
            updatedFeed.entries[id].updated = updated;
            updatedFeed.entries[id].link = link;
            updatedFeed.entries[id].removed = false;
            updatedFeed.entries[id].hasEnclosure = hasEnclosure;
            updatedFeed.entries[id].image = image;
            updatedFeed.entries[id].state = RecordState::Modified;
            qCDebug(kastsUpdater) << "episode details have been updated:" << id;
        } else {
            updatedFeed.entries[id].state = RecordState::Unmodified;
            qCDebug(kastsUpdater) << "episode details are unchanged:" << id;
        }
    } else {
        isNewOrModified = true;
        EntryUpdateDetails entryDetails;
        entryDetails.entryuid = 0; // to be replaced by autoincremented value when added to DB
        entryDetails.feeduid = updatedFeed.feeduid;
        entryDetails.id = id;
        entryDetails.title = title;
        entryDetails.content = content;
        entryDetails.created = created;
        entryDetails.updated = updated;
        entryDetails.link = link;
        entryDetails.read = read;
        entryDetails.isNew = isNew;
        entryDetails.hasEnclosure = hasEnclosure;
        entryDetails.image = image;
        entryDetails.playPosition = 0;
        entryDetails.state = RecordState::New;
        updatedFeed.entries[id] = entryDetails;
        qCDebug(kastsUpdater) << "this is a new episode:" << id;
    }

    if (!updatedFeed.entryOrder.contains(id)) {
        updatedFeed.entryOrder.append(id);
    }

    // NOTE: do not put the method calls below inline with the or-operators
    // the function calls will be short-circuited!

    // Process authors
    const bool isUpdateEntryAuthors = processEntryAuthors(id, entry->authors(), otherItems, updatedFeed);

    // Process chapters
    const bool isUpdateChapters = processChapters(id, otherItems, entry->link(), updatedFeed);

    // Process enclosures
    const bool isUpdateEnclosures = processEnclosures(id, entry->enclosures(), updatedFeed);

    return isNewOrModified || isUpdateEntryAuthors || isUpdateChapters
        || isUpdateEnclosures; // this is a new or updated entry, or an enclosure, chapter or author has been changed/added
}

bool UpdateFeedJob::processEntryAuthors(const QString &id,
                                        const QList<Syndication::PersonPtr> &authors,
                                        const QMultiMap<QString, QDomElement> &otherItems,
                                        DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool newOrModifiedAuthors = false;

    if (authors.count() > 0) {
        for (const auto &author : authors) {
            const bool updateEntryAuthor = processEntryAuthor(id, author->name(), author->email(), updatedFeed);
            newOrModifiedAuthors = newOrModifiedAuthors || updateEntryAuthor;
        }
    } else {
        // As fallback, check if there is itunes "author" information
        Syndication::PersonPtr author;
        QString authorName = otherItems.value(QStringLiteral("http://www.itunes.com/dtds/podcast-1.0.dtdauthor")).text();
        if (authorName.isEmpty()) {
            const bool updateEntryAuthor = processEntryAuthor(id, authorName, QLatin1String(""), updatedFeed);
            newOrModifiedAuthors = newOrModifiedAuthors || updateEntryAuthor;
        }
    }

    return newOrModifiedAuthors;
}

bool UpdateFeedJob::processEntryAuthor(const QString &id, const QString &name, const QString &email, DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool isNewOrModified = false;

    // check against existing authors already in database
    if (updatedFeed.entries[id].authors.contains(name)) {
        if (updatedFeed.entries[id].authors[name].email != email) {
            isNewOrModified = true;
            updatedFeed.entries[id].authors[name].email = email;
            updatedFeed.entries[id].authors[name].state = RecordState::Modified;
            qCDebug(kastsUpdater) << "author details have been updated for:" << id << name;
        } else {
            updatedFeed.entries[id].authors[name].state = RecordState::Unmodified;
            qCDebug(kastsUpdater) << "author details are unchanged:" << id << name;
        }
    } else {
        isNewOrModified = true;
        AuthorUpdateDetails authorDetails;
        authorDetails.name = name;
        authorDetails.email = email;
        authorDetails.state = RecordState::New;
        updatedFeed.entries[id].authors[name] = authorDetails;
        qCDebug(kastsUpdater) << "this is a new author:" << id << name;
    }

    return isNewOrModified;
}

bool UpdateFeedJob::processEnclosures(const QString &id, const QList<Syndication::EnclosurePtr> &enclosures, DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool anyEnclosureUpdated = false;

    for (const Syndication::EnclosurePtr &enclosure : enclosures) {
        bool isNewEnclosure = true;
        bool isUpdateEnclosure = false;

        int duration = enclosure->duration();
        int size = enclosure->length();
        QString type = enclosure->type();
        QString url = enclosure->url();

        if (updatedFeed.entries[id].enclosures.contains(url)) {
            isNewEnclosure = false;
            if ((updatedFeed.entries[id].enclosures[url].type != type)) {
                isUpdateEnclosure = true;
                updatedFeed.entries[id].enclosures[url].type = type;
                updatedFeed.entries[id].enclosures[url].state = RecordState::Modified;
                qCDebug(kastsUpdater) << "enclosure details have been updated for:" << id << url;
            } else {
                updatedFeed.entries[id].enclosures[url].state = RecordState::Unmodified;
                qCDebug(kastsUpdater) << "enclosure details are unchanged:" << id << url;
            }

            // Check if entry title or enclosure URL has changed
            if (updatedFeed.entries[id].title != updatedFeed.entries[id].oldTitle) {
                QString oldFilename = StorageManager::enclosurePath(updatedFeed.entries[id].oldTitle, url, updatedFeed.dirname);
                QString newFilename = StorageManager::enclosurePath(updatedFeed.entries[id].title, url, updatedFeed.dirname);
                QFile::rename(oldFilename, newFilename);
            }
        } else {
            EnclosureUpdateDetails enclosureDetails;
            enclosureDetails.enclosureuid = 0; // this will be set once the enclosure is written to the database
            enclosureDetails.duration = duration;
            enclosureDetails.size = size;
            enclosureDetails.type = type;
            enclosureDetails.url = url;
            enclosureDetails.downloaded = DataTypes::Downloadable;
            enclosureDetails.state = RecordState::New;
            updatedFeed.entries[id].enclosures[url] = enclosureDetails;
            qCDebug(kastsUpdater) << "this is a new enclosure:" << id << url;
        }

        if (!updatedFeed.entries[id].enclosureOrder.contains(url)) {
            updatedFeed.entries[id].enclosureOrder.append(url);
        }

        anyEnclosureUpdated = anyEnclosureUpdated || isNewEnclosure || isUpdateEnclosure;
    }

    return anyEnclosureUpdated;
}

bool UpdateFeedJob::processChapters(const QString &id,
                                    const QMultiMap<QString, QDomElement> &otherItems,
                                    const QString &link,
                                    DataTypes::FeedUpdateDetails &updatedFeed)
{
    bool newOrModifiedChapters = false;

    if (otherItems.value(QStringLiteral("http://podlove.org/simple-chapterschapters")).hasChildNodes()) {
        QDomNodeList nodelist = otherItems.value(QStringLiteral("http://podlove.org/simple-chapterschapters")).childNodes();
        for (int i = 0; i < nodelist.length(); i++) {
            if (nodelist.item(i).nodeName() == QStringLiteral("psc:chapter")) {
                QDomElement element = nodelist.at(i).toElement();
                QString title = element.attribute(QStringLiteral("title"));
                QString start = element.attribute(QStringLiteral("start"));
                QStringList startParts = start.split(QStringLiteral(":"));
                // Some podcasts use colon for milliseconds as well
                while (startParts.count() > 3) {
                    startParts.removeLast();
                }
                qint64 startInt = 0;
                for (const QString &part : std::as_const(startParts)) {
                    // strip off decimal point if it's present
                    startInt = part.split(QStringLiteral("."))[0].toLongLong() + startInt * 60;
                }
                qCDebug(kastsUpdater) << "Found chapter mark:" << start << "; in seconds:" << startInt;
                QString image = element.attribute(QStringLiteral("image"));

                bool isNewOrModified = false;

                // check against existing enclosures already in database
                if (updatedFeed.entries[id].chapters.contains(startInt)) {
                    if ((updatedFeed.entries[id].chapters[startInt].title != title) || (updatedFeed.entries[id].chapters[startInt].link != link)
                        || (updatedFeed.entries[id].chapters[startInt].image != image)) {
                        isNewOrModified = true;
                        updatedFeed.entries[id].chapters[startInt].title = title;
                        updatedFeed.entries[id].chapters[startInt].link = link;
                        updatedFeed.entries[id].chapters[startInt].image = image;
                        updatedFeed.entries[id].chapters[startInt].state = RecordState::Modified;
                        qCDebug(kastsUpdater) << "chapter details have been updated for:" << id << start;
                    } else {
                        updatedFeed.entries[id].chapters[startInt].state = RecordState::Unmodified;
                        qCDebug(kastsUpdater) << "chapter details are unchanged:" << id << start;
                    }
                } else {
                    isNewOrModified = true;
                    ChapterUpdateDetails chapterDetails;
                    chapterDetails.start = startInt;
                    chapterDetails.title = title;
                    chapterDetails.link = link;
                    chapterDetails.image = image;
                    chapterDetails.state = RecordState::New;
                    updatedFeed.entries[id].chapters[startInt] = chapterDetails;
                    qCDebug(kastsUpdater) << "this is a new chapter:" << id << start;
                }
                newOrModifiedChapters = newOrModifiedChapters || isNewOrModified;
            }
        }
    }

    return newOrModifiedChapters;
}

void UpdateFeedJob::writeToDatabase(DataTypes::FeedUpdateDetails &updatedFeed)
{
    QSet<qint64> newEntryuids, updatedEntryuids;

    QSqlQuery writeQuery(QSqlDatabase::database(m_dbConnectionName));

    dbTransaction();

    // update feed details
    writeQuery.prepare(
        QStringLiteral("UPDATE Feeds SET url=:url, name=:name, image=:image, link=:link, description=:description, lastUpdated=:lastUpdated, dirname=:dirname "
                       "WHERE feeduid=:feeduid;"));
    writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
    writeQuery.bindValue(QStringLiteral(":url"), updatedFeed.url);
    writeQuery.bindValue(QStringLiteral(":name"), updatedFeed.name);
    writeQuery.bindValue(QStringLiteral(":link"), updatedFeed.link);
    writeQuery.bindValue(QStringLiteral(":description"), updatedFeed.description);
    writeQuery.bindValue(QStringLiteral(":lastUpdated"), updatedFeed.lastUpdated);
    writeQuery.bindValue(QStringLiteral(":image"), updatedFeed.image);
    writeQuery.bindValue(QStringLiteral(":dirname"), updatedFeed.dirname);
    // we only write the new lastHash to the database after entries etc. have
    // all been updated!
    dbExecute(writeQuery);
    writeQuery.clear(); // make sure this writeQuery is not blocking anything anymore

    // new feed authors
    writeQuery.prepare(QStringLiteral("INSERT INTO FeedAuthors (feeduid, name, email) VALUES (:feeduid, :name, :email);"));
    for (const AuthorUpdateDetails &authorDetails : std::as_const(updatedFeed.authors)) {
        if (authorDetails.state == RecordState::New) {
            writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
            writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
            writeQuery.bindValue(QStringLiteral(":email"), authorDetails.email);
            dbExecute(writeQuery);
        }
    }
    writeQuery.clear();

    // update feed authors
    writeQuery.prepare(QStringLiteral("UPDATE FeedAuthors SET email=:email WHERE feeduid=:feeduid AND name=:name;"));
    for (const AuthorUpdateDetails &authorDetails : std::as_const(updatedFeed.authors)) {
        if (authorDetails.state == RecordState::Modified) {
            writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
            writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
            writeQuery.bindValue(QStringLiteral(":email"), authorDetails.email);
            dbExecute(writeQuery);
        }
    }
    writeQuery.clear();

    // deleted removed feed authors
    writeQuery.prepare(QStringLiteral("DELETE FROM FeedAuthors WHERE feeduid=:feeduid and name=:name;"));
    for (const AuthorUpdateDetails &authorDetails : std::as_const(updatedFeed.authors)) {
        if (authorDetails.state == RecordState::Deleted) {
            writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
            writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
            dbExecute(writeQuery);
            qCDebug(kastsUpdater) << "deleted old feed author:" << updatedFeed.feeduid << authorDetails.name;
        }
    }
    writeQuery.clear();

    // new entries
    writeQuery.prepare(
        QStringLiteral("INSERT INTO Entries"
                       "(feeduid, id, title, content, created, updated, link, read, new, image, favorite, playposition, removed, playedtime, lastplayeddate)"
                       "VALUES (:feeduid, :id, :title, :content, :created, :updated, :link, :read, :new, :image, :favorite, :playposition, :removed, "
                       ":playedtime, :lastplayeddate);"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.state == RecordState::New) {
            writeQuery.bindValue(QStringLiteral(":feeduid"), entryDetails.feeduid);
            writeQuery.bindValue(QStringLiteral(":id"), entryDetails.id);
            writeQuery.bindValue(QStringLiteral(":title"), entryDetails.title);
            writeQuery.bindValue(QStringLiteral(":content"), entryDetails.content);
            writeQuery.bindValue(QStringLiteral(":created"), entryDetails.created);
            writeQuery.bindValue(QStringLiteral(":updated"), entryDetails.updated);
            writeQuery.bindValue(QStringLiteral(":link"), entryDetails.link);
            writeQuery.bindValue(QStringLiteral(":read"), entryDetails.read);
            writeQuery.bindValue(QStringLiteral(":new"), entryDetails.isNew);
            writeQuery.bindValue(QStringLiteral(":image"), entryDetails.image);
            writeQuery.bindValue(QStringLiteral(":favorite"), false);
            writeQuery.bindValue(QStringLiteral(":playposition"), entryDetails.playPosition);
            writeQuery.bindValue(QStringLiteral(":removed"), false);
            writeQuery.bindValue(QStringLiteral(":playedtime"), 0);
            writeQuery.bindValue(QStringLiteral(":lastplayeddate"), 0);
            if (dbExecute(writeQuery)) {
                QVariant lastId = writeQuery.lastInsertId();
                if (lastId.isValid()) {
                    updatedFeed.entries[entryDetails.id].entryuid = lastId.toLongLong();
                    newEntryuids.insert(lastId.toLongLong());
                } else {
                    qCDebug(kastsUpdater) << "new episode did not get a valid entryuid" << entryDetails.id;
                }
            }
        }
    }
    writeQuery.clear();

    // update entries
    writeQuery.prepare(
        QStringLiteral("UPDATE Entries SET id=:id, title=:title, content=:content, created=:created, updated=:updated, link=:link, "
                       "image=:image WHERE entryuid=:entryuid;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.state == RecordState::Modified) {
            updatedEntryuids.insert(entryDetails.entryuid);
            writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
            writeQuery.bindValue(QStringLiteral(":id"), entryDetails.id);
            writeQuery.bindValue(QStringLiteral(":title"), entryDetails.title);
            writeQuery.bindValue(QStringLiteral(":content"), entryDetails.content);
            writeQuery.bindValue(QStringLiteral(":created"), entryDetails.created);
            writeQuery.bindValue(QStringLiteral(":updated"), entryDetails.updated);
            writeQuery.bindValue(QStringLiteral(":link"), entryDetails.link);
            writeQuery.bindValue(QStringLiteral(":image"), entryDetails.image);
            dbExecute(writeQuery);
        }
    }
    writeQuery.clear();

    // removed entries
    // rather than actually remove the episodes, we mark them as such through
    // the column "removed"
    writeQuery.prepare(QStringLiteral("UPDATE Entries SET removed=:removed WHERE entryuid=:entryuid;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.state == RecordState::Deleted && !entryDetails.removed) {
            updatedEntryuids.insert(entryDetails.entryuid);
            writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
            writeQuery.bindValue(QStringLiteral(":removed"), true);
            dbExecute(writeQuery);
        }
    }
    writeQuery.clear();

    // new authors
    writeQuery.prepare(QStringLiteral("INSERT INTO EntryAuthors (entryuid, name, email) VALUES (:entryuid, :name, :email);"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.entryuid == 0) {
            qCDebug(kastsUpdater) << "new episode did not get a valid entryuid; skipping authors for id:" << entryDetails.id;
        } else {
            for (const AuthorUpdateDetails &authorDetails : std::as_const(entryDetails.authors)) {
                if (authorDetails.state == RecordState::New) {
                    updatedEntryuids.insert(entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
                    writeQuery.bindValue(QStringLiteral(":email"), authorDetails.email);
                    dbExecute(writeQuery);
                }
            }
        }
    }
    writeQuery.clear();

    // update authors
    writeQuery.prepare(QStringLiteral("UPDATE EntryAuthors SET email=:email WHERE entryuid=:entryuid AND name=:name;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        for (const AuthorUpdateDetails &authorDetails : std::as_const(entryDetails.authors)) {
            if (authorDetails.state == RecordState::Modified) {
                updatedEntryuids.insert(entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
                writeQuery.bindValue(QStringLiteral(":email"), authorDetails.email);
                dbExecute(writeQuery);
            }
        }
    }
    writeQuery.clear();

    // delete entry authors that were removed
    writeQuery.prepare(QStringLiteral("DELETE FROM EntryAuthors WHERE entryuid=:entryuid AND name=:name;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.state != RecordState::Deleted) {
            for (const AuthorUpdateDetails &authorDetails : std::as_const(entryDetails.authors)) {
                if (authorDetails.state == RecordState::Deleted) {
                    updatedEntryuids.insert(entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":name"), authorDetails.name);
                    dbExecute(writeQuery);
                    qCDebug(kastsUpdater) << "deleted old entry author:" << updatedFeed.feeduid << entryDetails.entryuid << authorDetails.name;
                }
            }
        }
    }
    writeQuery.clear();

    // new enclosures
    writeQuery.prepare(
        QStringLiteral("INSERT INTO Enclosures (entryuid, feeduid, url, duration, size, type, downloaded, downloaddate) VALUES (:entryuid, :feeduid, "
                       ":url, :duration, :size, :type, :downloaded, :downloaddate);"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.entryuid == 0) {
            qCDebug(kastsUpdater) << "new episode did not get a valid entryuid; skipping enclosures for id:" << entryDetails.id;
        } else {
            for (const EnclosureUpdateDetails &enclosureDetails : std::as_const(entryDetails.enclosures)) {
                if (enclosureDetails.state == RecordState::New) {
                    updatedEntryuids.insert(entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":feeduid"), entryDetails.feeduid);
                    writeQuery.bindValue(QStringLiteral(":duration"), enclosureDetails.duration);
                    writeQuery.bindValue(QStringLiteral(":size"), enclosureDetails.size);
                    writeQuery.bindValue(QStringLiteral(":type"), enclosureDetails.type);
                    writeQuery.bindValue(QStringLiteral(":url"), enclosureDetails.url);
                    writeQuery.bindValue(QStringLiteral(":downloaded"), DataTypes::statusToDb(enclosureDetails.downloaded));
                    writeQuery.bindValue(QStringLiteral(":downloaddate"), 0);
                    dbExecute(writeQuery);
                }
            }
        }
    }
    writeQuery.clear();

    // update enclosures
    writeQuery.prepare(
        QStringLiteral("UPDATE Enclosures SET duration=:duration, size=:size, type=:type, url=:url WHERE entryuid=:entryuid "
                       "AND enclosureuid=:enclosureuid;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        for (const EnclosureUpdateDetails &enclosureDetails : std::as_const(entryDetails.enclosures)) {
            if (enclosureDetails.state == RecordState::Modified) {
                updatedEntryuids.insert(entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":enclosureuid"), enclosureDetails.enclosureuid);
                writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":duration"), enclosureDetails.duration);
                writeQuery.bindValue(QStringLiteral(":size"), enclosureDetails.size);
                writeQuery.bindValue(QStringLiteral(":type"), enclosureDetails.type);
                writeQuery.bindValue(QStringLiteral(":url"), enclosureDetails.url);
                dbExecute(writeQuery);
            }
        }
    }
    writeQuery.clear();

    // delete removed enclosures
    writeQuery.prepare(QStringLiteral("DELETE FROM Enclosures WHERE enclosureuid=:enclosureuid;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.state != RecordState::Deleted) {
            for (const EnclosureUpdateDetails &enclosureDetails : std::as_const(entryDetails.enclosures)) {
                if (enclosureDetails.state == RecordState::Deleted) {
                    updatedEntryuids.insert(entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":enclosureuid"), enclosureDetails.enclosureuid);
                    dbExecute(writeQuery);
                    qCDebug(kastsUpdater) << "deleted old enclosure:" << updatedFeed.feeduid << enclosureDetails.enclosureuid << enclosureDetails.url;
                }
            }
        }
    }
    writeQuery.clear();

    // new chapters
    writeQuery.prepare(QStringLiteral("INSERT INTO Chapters (entryuid, start, title, link, image) VALUES (:entryuid, :start, :title, :link, :image);"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        if (entryDetails.entryuid == 0) {
            qCDebug(kastsUpdater) << "new episode did not get a valid entryuid; skipping chapters for id:" << entryDetails.id;
        } else {
            for (const ChapterUpdateDetails &chapterDetails : std::as_const(entryDetails.chapters)) {
                if (chapterDetails.state == RecordState::New) {
                    updatedEntryuids.insert(entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                    writeQuery.bindValue(QStringLiteral(":start"), chapterDetails.start);
                    writeQuery.bindValue(QStringLiteral(":title"), chapterDetails.title);
                    writeQuery.bindValue(QStringLiteral(":link"), chapterDetails.link);
                    writeQuery.bindValue(QStringLiteral(":image"), chapterDetails.image);
                    dbExecute(writeQuery);
                }
            }
        }
    }
    writeQuery.clear();

    // update chapters
    writeQuery.prepare(QStringLiteral("UPDATE Chapters SET title=:title, link=:link, image=:image WHERE entryuid=:entryuid AND start=:start;"));
    for (const EntryUpdateDetails &entryDetails : std::as_const(updatedFeed.entries)) {
        for (const ChapterUpdateDetails &chapterDetails : std::as_const(entryDetails.chapters)) {
            if (chapterDetails.state == RecordState::Modified) {
                updatedEntryuids.insert(entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":entryuid"), entryDetails.entryuid);
                writeQuery.bindValue(QStringLiteral(":start"), chapterDetails.start);
                writeQuery.bindValue(QStringLiteral(":title"), chapterDetails.title);
                writeQuery.bindValue(QStringLiteral(":link"), chapterDetails.link);
                writeQuery.bindValue(QStringLiteral(":image"), chapterDetails.image);
                dbExecute(writeQuery);
            }
        }
    }
    writeQuery.clear();

    // We don't delete chapters that haven't been found anymore, since they could also have been added through other means
    // e.g. id3 tags.

    // set custom amount of episodes to unread/new if required
    if (updatedFeed.isNew && (SettingsManager::self()->markUnreadOnNewFeed() == 1) && (SettingsManager::self()->markUnreadOnNewFeedCustomAmount() > 0)) {
        writeQuery.prepare(
            QStringLiteral("UPDATE Entries SET read=:read, new=:new WHERE entryuid in (SELECT entryuid FROM Entries WHERE feeduid =:feeduid ORDER BY updated "
                           "DESC LIMIT :recentUnread);"));
        writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
        writeQuery.bindValue(QStringLiteral(":read"), false);
        writeQuery.bindValue(QStringLiteral(":new"), true);
        writeQuery.bindValue(QStringLiteral(":recentUnread"), SettingsManager::self()->markUnreadOnNewFeedCustomAmount());
        dbExecute(writeQuery);
        writeQuery.clear();
    }

    if (updatedFeed.isNew) {
        // Finally, reset the new flag to false now that the new feed has been
        // fully processed.  If we would reset the flag sooner, then too many
        // episodes will get flagged as new if the initial import gets
        // interrupted somehow.
        writeQuery.prepare(QStringLiteral("UPDATE Feeds SET new=:new WHERE feeduid=:feeduid;"));
        writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
        writeQuery.bindValue(QStringLiteral(":new"), false);
        dbExecute(writeQuery);
        writeQuery.clear();
    }

    if (updatedFeed.lastHash != updatedFeed.oldLastHash) {
        writeQuery.prepare(QStringLiteral("UPDATE Feeds SET lastHash=:lastHash WHERE feeduid=:feeduid;"));
        writeQuery.bindValue(QStringLiteral(":feeduid"), updatedFeed.feeduid);
        writeQuery.bindValue(QStringLiteral(":lastHash"), updatedFeed.lastHash);
        dbExecute(writeQuery);
        writeQuery.clear();
    }

    if (dbCommit()) {
        // emit signals for new entries
        qCDebug(kastsUpdater) << "new episodes" << newEntryuids;
        Q_EMIT entriesAdded(newEntryuids.values());

        // emit signals for updated entries or entries with new/updated authors,
        // enclosures or chapters
        qCDebug(kastsUpdater) << "updated episodes" << updatedEntryuids;
        Q_EMIT entriesUpdated(updatedEntryuids.values());
    }
}

bool UpdateFeedJob::dbExecute(QSqlQuery &query)
{
    bool state = Database::executeThread(query);

    if (!state) {
        Q_EMIT error(ErrorLogModel::Type::Database,
                     i18nc("Database error message combining the error description (%1) and the DB query string (%2)",
                           "%1: %2",
                           query.lastError().text(),
                           query.lastQuery()));
    }

    return state;
}

bool UpdateFeedJob::dbTransaction()
{
    // use raw sqlite query to benefit from automatic retries on execute
    QSqlQuery query(QSqlDatabase::database(m_dbConnectionName));
    query.prepare(QStringLiteral("BEGIN IMMEDIATE TRANSACTION;"));
    return dbExecute(query);
}

bool UpdateFeedJob::dbCommit()
{
    // use raw sqlite query to benefit from automatic retries on execute
    QSqlQuery query(QSqlDatabase::database(m_dbConnectionName));
    query.prepare(QStringLiteral("COMMIT TRANSACTION;"));
    return dbExecute(query);
}

QString UpdateFeedJob::generateFeedDirname(const QString &name)
{
    // Generate directory name for enclosures based on feed name
    // NOTE: Any changes here require a database migration!
    QString dirBaseName = StorageManager::sanitizedFilePath(name);
    QString dirName = dirBaseName;

    QStringList dirNameList;
    QSqlQuery query(QSqlDatabase::database(m_dbConnectionName));
    query.prepare(QStringLiteral("SELECT name FROM Feeds;"));
    dbExecute(query);
    while (query.next()) {
        dirNameList << query.value(QStringLiteral("name")).toString();
    }

    // Check for duplicate names in database and on filesystem
    int numDups = 1; // Minimum to append is " (1)" if file already exists
    while (dirNameList.contains(dirName) || QDir(StorageManager::enclosureDirPath() + dirName).exists()) {
        dirName = QStringLiteral("%1 (%2)").arg(dirBaseName, QString::number(numDups));
        numDups++;
    }
    return dirName;
}

void UpdateFeedJob::abort()
{
    m_abort = true;
    Q_EMIT aborting();
}
