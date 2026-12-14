/**
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "datamanager.h"
#include "datamanagerlogging.h"

#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QList>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include "database.h"
#include "feed.h"
#include "fetcher.h"
#include "models/abstractepisodemodel.h"
#include "objectslogging.h"
#include "queuemodel.h"
#include "settingsmanager.h"
#include "sync/sync.h"
#include "utils/entryutils.h"
#include "utils/storagemanager.h"

DataManager::DataManager()
{
    // Delete played enclosures if set in settings
    QTimer::singleShot(0, this, &DataManager::deletePlayedEnclosures);

    qCDebug(kastsObjects) << "DataManager constructed" << this;
}

DataManager::~DataManager()
{
    qCDebug(kastsObjects) << "DataManager destructed" << this;
}

Feed *DataManager::getFeed(const qint64 feeduid) const
{
    if (feeduid > 0) {
        return new Feed(feeduid);
    } else {
        return nullptr;
    }
}

Feed *DataManager::getFeed(const QString &url,
                           const QString &name,
                           const QString &image,
                           const QString &link,
                           const QString &description,
                           const QString &authors,
                           const QDateTime &lastUpdated) const
{
    return new Feed(url, name, image, link, description, authors, lastUpdated);
}

DataTypes::EntryFeedDetails DataManager::getEntry(const qint64 entryuid) const
{
    DataTypes::EntryFeedDetails entry;

    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT * FROM Entries WHERE entryuid=:entryuid;"));
    query.bindValue(QStringLiteral(":entryuid"), entryuid);
    Database::instance().execute(query);
    if (query.next()) {
        entry.entryuid = query.value(QStringLiteral("entryuid")).toLongLong();
        entry.feeduid = query.value(QStringLiteral("feeduid")).toLongLong();
        entry.id = query.value(QStringLiteral("id")).toString();
        entry.title = query.value(QStringLiteral("title")).toString();
        entry.content = query.value(QStringLiteral("content")).toString();
        entry.created = query.value(QStringLiteral("created")).toLongLong();
        entry.updated = query.value(QStringLiteral("updated")).toLongLong();
        entry.read = query.value(QStringLiteral("read")).toBool();
        entry.isNew = query.value(QStringLiteral("new")).toBool();
        entry.favorite = query.value(QStringLiteral("favorite")).toBool();
        entry.playPosition = query.value(QStringLiteral("playposition")).toLongLong();
        entry.removed = query.value(QStringLiteral("removed")).toBool();
        entry.link = query.value(QStringLiteral("link")).toString();
        entry.hasEnclosure = false;
        entry.image = query.value(QStringLiteral("image")).toString();
    }
    query.finish();

    query.prepare(QStringLiteral("SELECT * FROM Enclosures WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type LIKE '%video%') ORDER BY enclosureuid;"));
    entry.enclosure = {};
    query.bindValue(QStringLiteral(":entryuid"), entryuid);
    Database::instance().execute(query);
    if (query.next()) {
        entry.enclosure.enclosureuid = query.value(QStringLiteral("enclosureuid")).toLongLong();
        entry.enclosure.type = query.value(QStringLiteral("type")).toString();
        entry.enclosure.duration = query.value(QStringLiteral("duration")).toLongLong();
        entry.enclosure.size = query.value(QStringLiteral("size")).toLongLong();
        entry.enclosure.downloadSize = -1;
        entry.enclosure.url = query.value(QStringLiteral("url")).toString();
        entry.enclosure.status = DataTypes::dbToStatus(query.value(QStringLiteral("downloaded")).toInt());
        entry.hasEnclosure = true;
    }
    query.finish();

    QStringList authors;
    query.prepare(QStringLiteral("SELECT name FROM EntryAuthors WHERE entryuid=:entryuid;"));
    query.bindValue(QStringLiteral(":entryuid"), entryuid);
    Database::instance().execute(query);
    while (query.next()) {
        authors += query.value(QStringLiteral("name")).toString();
    }
    entry.authors = EntryUtils::combineAuthors(authors);

    // TODO: add more fields; these are the only ones that are currently used
    // in combination with EntryDetails, i.e. in AudioManager and EpisodeModels
    query.prepare(QStringLiteral("SELECT feeduid, name, image, dirname, archived FROM Feeds WHERE feeduid=:feeduid"));
    query.bindValue(QStringLiteral(":feeduid"), entry.feeduid);
    Database::instance().execute(query);
    if (query.next()) {
        entry.feed.feeduid = query.value(QStringLiteral("feeduid")).toLongLong();
        entry.feed.name = query.value(QStringLiteral("name")).toString();
        entry.feed.image = query.value(QStringLiteral("image")).toString();
        entry.feed.dirname = query.value(QStringLiteral("dirname")).toString();
        entry.feed.archived = query.value(QStringLiteral("archived")).toBool();
    }

    authors.clear();
    query.prepare(QStringLiteral("SELECT name FROM FeedAuthors WHERE feeduid=:feeduid"));
    query.bindValue(QStringLiteral(":feeduid"), entry.feeduid);
    Database::instance().execute(query);
    while (query.next()) {
        authors += query.value(QStringLiteral("name")).toString();
    }
    entry.feed.authors = EntryUtils::combineAuthors(authors);

    return entry;
}

void DataManager::removeFeed(const qint64 feeduid) const
{
    QList<qint64> feeduids;
    feeduids << feeduid;
    removeFeeds(feeduids);
}

void DataManager::removeFeeds(const QList<qint64> &feeduids) const
{
    for (const qint64 feeduid : std::as_const(feeduids)) {
        if (feeduid > 0) {
            qCDebug(kastsDataManager) << "deleting feed" << feeduid << "with url" << feeduid;

            // Get required info for feed to be able to remove it
            QString feedDirName;
            QSqlQuery query;
            query.prepare(QStringLiteral("SELECT dirname FROM Feeds WHERE feeduid=:feeduid;"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);
            while (query.next()) {
                feedDirName = query.value(QStringLiteral("dirname")).toString();
            }
            query.finish();

            // Get list of entries for this feed
            QList<qint64> entries;
            query.prepare(QStringLiteral("SELECT entryuid FROM Entries WHERE feeduid=:feeduid;"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);
            while (query.next()) {
                entries += query.value(QStringLiteral("entryuid")).toLongLong();
            }
            query.finish();

            // Remove entries from Queue
            bulkQueueStatus(false, entries);

            qCDebug(kastsDataManager) << "delete entries of" << feeduid;
            // first remove downloaded enclosures
            bulkDeleteEnclosures(entries);

            QDir enclosureDir = QDir(StorageManager::enclosureDirPath() + feedDirName);
            if (!feedDirName.isEmpty() && enclosureDir.exists()) {
                qCDebug(kastsDataManager) << "Remove feed enclosure download directory" << feedDirName << "for feed" << feeduid;
                enclosureDir.removeRecursively();
            }

            // Then delete everything from the database
            qCDebug(kastsDataManager) << "delete database part of" << feeduid;

            Database::instance().transaction();
            // Delete FeedAuthors
            query.prepare(QStringLiteral("DELETE FROM FeedAuthors WHERE feeduid=:feeduid;"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete EntryAuthors
            query.prepare(QStringLiteral("DELETE FROM EntryAuthors WHERE entryuid IN (SELECT entryuid FROM Entries WHERE feeduid=:feeduid);"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete Chapters
            query.prepare(QStringLiteral("DELETE FROM Chapters WHERE entryuid IN (SELECT entryuid FROM Entries WHERE feeduid=:feeduid);"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete Enclosures
            query.prepare(QStringLiteral("DELETE FROM Enclosures WHERE entryuid IN (SELECT entryuid FROM Entries WHERE feeduid=:feeduid);"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete EpisodeActions
            query.prepare(QStringLiteral("DELETE FROM EpisodeActions WHERE id IN (SELECT id FROM Entries WHERE feeduid=:feeduid);"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete Entries
            query.prepare(QStringLiteral("DELETE FROM Entries WHERE feeduid=:feeduid;"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);

            // Delete Feed
            query.prepare(QStringLiteral("DELETE FROM Feeds WHERE feeduid=:feeduid;"));
            query.bindValue(QStringLiteral(":feeduid"), feeduid);
            Database::instance().execute(query);
            Database::instance().commit();

            // Save this action to the database (including timestamp) in order to be
            // able to sync with remote services
            Sync::instance().storeRemoveFeedAction(feeduid);

            Q_EMIT feedRemoved(feeduid);
        }
    }

    // if settings allow, then upload these changes immediately to sync server
    Sync::instance().doQuickSync();
}

void DataManager::addFeed(const QString &url) const
{
    addFeeds(QStringList(url), true);
}

void DataManager::addFeeds(const QStringList &urls, const bool fetch) const
{
    // First check if the URLs are not empty
    // TODO: Add more checks like checking if URLs exist; however this will mean async...
    QStringList newUrls;
    for (const QString &url : urls) {
        if (!url.trimmed().isEmpty() && !feedExists(url)) {
            qCDebug(kastsDataManager) << "Feed already exists or URL is empty" << url.trimmed();
            newUrls << QUrl::fromUserInput(url.trimmed()).toString();
        }
    }

    if (newUrls.count() == 0)
        return;

    // This method will add the relevant internal data structures, and then add
    // a preliminary entry into the database.  Those details (as well as entries,
    // authors and enclosures) will be updated by calling Fetcher::fetch() which
    // will trigger a full update of the feed and all related items.
    for (const QString &url : std::as_const(newUrls)) {
        qint64 feeduid = 0;
        qCDebug(kastsDataManager) << "Adding new feed:" << url;

        Database::instance().transaction();
        QSqlQuery query;
        query.prepare(QStringLiteral(
            "INSERT INTO Feeds (name, url, image, link, description, subscribed, lastUpdated, new, dirname, lastHash, filterType, sortType, archived) "
            "VALUES (:name, :url, :image, :link, :description, :subscribed, :lastUpdated, :new, :dirname, :lastHash, :filterType, :sortType, :archived);"));
        query.bindValue(QStringLiteral(":name"), url);
        query.bindValue(QStringLiteral(":url"), url);
        query.bindValue(QStringLiteral(":image"), QLatin1String(""));
        query.bindValue(QStringLiteral(":link"), QLatin1String(""));
        query.bindValue(QStringLiteral(":description"), QLatin1String(""));
        query.bindValue(QStringLiteral(":subscribed"), QDateTime::currentSecsSinceEpoch());
        query.bindValue(QStringLiteral(":lastUpdated"), 0);
        query.bindValue(QStringLiteral(":new"), true);
        query.bindValue(QStringLiteral(":dirname"), QLatin1String(""));
        query.bindValue(QStringLiteral(":lastHash"), QLatin1String(""));
        query.bindValue(QStringLiteral(":filterType"), 0);
        query.bindValue(QStringLiteral(":sortType"), 0);
        query.bindValue(QStringLiteral(":archived"), false);
        if (Database::instance().execute(query)) {
            QVariant lastId = query.lastInsertId();
            if (lastId.isValid()) {
                feeduid = lastId.toInt();
            } else {
                qCDebug(kastsDataManager) << "new feed did not get a valid feeduid" << url << feeduid;
                return;
            }
        }
        Database::instance().commit();

        // Save this action to the database (including timestamp) in order to be
        // able to sync with remote services
        Sync::instance().storeAddFeedAction(url);

        Q_EMIT feedAdded(feeduid);
    }

    if (fetch) {
        Fetcher::instance().fetch(newUrls);
    }

    // if settings allow, upload these changes immediately to sync servers
    Sync::instance().doQuickSync();
}

void DataManager::archiveFeeds(const QList<qint64> &feeduids) const
{
    Database::instance().transaction();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE Feeds SET archived=1 WHERE feeduid=:feeduid;"));
    for (const qint64 feeduid : std::as_const(feeduids)) {
        query.bindValue(QStringLiteral(":feeduid"), feeduid);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    Q_EMIT feedsArchived(feeduids);
}

void DataManager::unarchiveFeeds(const QList<qint64> &feeduids) const
{
    Database::instance().transaction();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE Feeds SET archived=0 WHERE feeduid=:feeduid;"));
    for (const qint64 feeduid : std::as_const(feeduids)) {
        query.bindValue(QStringLiteral(":feeduid"), feeduid);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    Q_EMIT feedsUnarchived(feeduids);
}

qint64 DataManager::lastPlayingEntry() const
{
    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT entryuid FROM Queue WHERE playing=:playing;"));
    query.bindValue(QStringLiteral(":playing"), true);
    Database::instance().execute(query);
    if (!query.next())
        return 0;
    return query.value(QStringLiteral("entryuid")).toLongLong();
}

void DataManager::setLastPlayingEntry(const qint64 entryuid) const
{
    Database::instance().transaction();
    QSqlQuery query;
    // First set playing to false for all Queue items
    query.prepare(QStringLiteral("UPDATE Queue SET playing=:playing;"));
    query.bindValue(QStringLiteral(":playing"), false);
    Database::instance().execute(query);
    // Now set the correct track to playing=true
    query.prepare(QStringLiteral("UPDATE Queue SET playing=:playing WHERE entryuid=:entryuid;"));
    query.bindValue(QStringLiteral(":playing"), true);
    query.bindValue(QStringLiteral(":entryuid"), entryuid);
    Database::instance().execute(query);
    Database::instance().commit();
}

void DataManager::deletePlayedEnclosures()
{
    if (SettingsManager::self()->autoDeleteOnPlayed() == 2 || SettingsManager::self()->autoDeleteOnAge()) {
        QSqlQuery query;
        QSet<qint64> entriesToBeDeleted;

        if (SettingsManager::self()->autoDeleteOnPlayed() == 2) {
            query.prepare(
                QStringLiteral("SELECT * FROM Entries JOIN Feeds ON Entries.feeduid = Feeds.feeduid "
                               "INNER JOIN Enclosures ON Entries.entryuid = Enclosures.entryuid WHERE Feeds.archived = 0 AND "
                               "(downloaded=:downloaded OR downloaded=:partiallydownloaded) AND (read=:read);"));

            query.bindValue(QStringLiteral(":downloaded"), DataTypes::statusToDb(DataTypes::Downloaded));
            query.bindValue(QStringLiteral(":partiallydownloaded"), DataTypes::statusToDb(DataTypes::PartiallyDownloaded));
            query.bindValue(QStringLiteral(":read"), true);

            Database::instance().execute(query);
            while (query.next()) {
                if (!SettingsManager::self()->keepFavorites() || !query.value(QStringLiteral("favorite")).toBool()) {
                    qCDebug(kastsDataManager) << "Found entry which has been downloaded and is marked as played; deleting now:"
                                              << query.value(QStringLiteral("entryuid")).toLongLong();
                    entriesToBeDeleted += query.value(QStringLiteral("entryuid")).toLongLong();
                }
            }
            query.finish();
        }

        if (SettingsManager::self()->autoDeleteOnAge()) {
            const qint64 autoDeleteAge = QDateTime::currentDateTime().addDays(-SettingsManager::self()->autoDeleteOnAgeInterval()).toSecsSinceEpoch();

            query.prepare(
                QStringLiteral("SELECT * FROM Entries JOIN Feeds ON Entries.feeduid = Feeds.feeduid "
                               "INNER JOIN Enclosures ON Entries.entryuid = Enclosures.entryuid WHERE Feeds.archived = 0 AND "
                               "(downloaded=:downloaded OR downloaded=:partiallydownloaded) AND (Enclosures.downloaddate < :downloaddate) AND "
                               "(Enclosures.downloaddate > 0);"));

            query.bindValue(QStringLiteral(":downloaded"), DataTypes::statusToDb(DataTypes::Downloaded));
            query.bindValue(QStringLiteral(":partiallydownloaded"), DataTypes::statusToDb(DataTypes::PartiallyDownloaded));
            query.bindValue(QStringLiteral(":downloaddate"), autoDeleteAge);

            Database::instance().execute(query);
            while (query.next()) {
                if (!SettingsManager::self()->keepFavorites() || !query.value(QStringLiteral("favorite")).toBool()) {
                    qCDebug(kastsDataManager) << "Found entry which has been downloaded and is too old; deleting now:"
                                              << query.value(QStringLiteral("entryuid")).toLongLong();
                    entriesToBeDeleted += query.value(QStringLiteral("entryuid")).toLongLong();
                }
            }
            query.finish();
        }

        bulkDeleteEnclosures(entriesToBeDeleted.values());
    }
}

void DataManager::importFeeds(const QString &path) const
{
    QUrl url(path);
    QFile file(url.isLocalFile() ? url.toLocalFile() : url.toString());

    if (file.open(QIODevice::ReadOnly)) {
        QStringList urls;
        QXmlStreamReader xmlReader(&file);
        while (!xmlReader.atEnd()) {
            xmlReader.readNext();
            if (xmlReader.tokenType() == 4 && xmlReader.attributes().hasAttribute(QStringLiteral("xmlUrl"))) {
                urls += xmlReader.attributes().value(QStringLiteral("xmlUrl")).toString();
            }
        }
        qCDebug(kastsDataManager) << "Start importing urls:" << urls;
        addFeeds(urls, true);
    }
    // TODO: Report error when file cannot be opened
}

void DataManager::exportFeeds(const QString &path) const
{
    QUrl url(path);
    QFile file(url.isLocalFile() ? url.toLocalFile() : url.toString());
    if (file.open(QIODevice::WriteOnly)) {
        QXmlStreamWriter xmlWriter(&file);
        xmlWriter.setAutoFormatting(true);
        xmlWriter.writeStartDocument(QStringLiteral("1.0"));
        xmlWriter.writeStartElement(QStringLiteral("opml"));
        xmlWriter.writeAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
        xmlWriter.writeEmptyElement(QStringLiteral("head"));
        xmlWriter.writeStartElement(QStringLiteral("body"));
        QSqlQuery query;
        query.prepare(QStringLiteral("SELECT url, name FROM Feeds;"));
        Database::instance().execute(query);
        while (query.next()) {
            xmlWriter.writeEmptyElement(QStringLiteral("outline"));
            xmlWriter.writeAttribute(QStringLiteral("xmlUrl"), query.value(0).toString());
            xmlWriter.writeAttribute(QStringLiteral("title"), query.value(1).toString());
        }
        xmlWriter.writeEndElement();
        xmlWriter.writeEndElement();
        xmlWriter.writeEndDocument();
    }
    // TODO: Report error when file could not be opened
}

bool DataManager::feedExists(const QString &url) const
{
    // using cleanUrl to do "fuzzy" check on the podcast URL
    QString cleanedUrl = cleanUrl(url);
    QStringList urls;

    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT url FROM Feeds;"));
    Database::instance().execute(query);
    while (query.next()) {
        urls += cleanUrl(query.value(QStringLiteral("url")).toString());
    }

    if (urls.contains(cleanedUrl)) {
        return true;
    }
    return false;
}

void DataManager::bulkMarkReadByIndex(bool state, const QModelIndexList &list) const
{
    bulkMarkRead(state, getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkMarkRead(bool state, const QList<qint64> &entryuids) const
{
    QSet<qint64> feeduids;

    Database::instance().transaction();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE Entries SET read=:read WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        query.bindValue(QStringLiteral(":read"), state);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    query.prepare(QStringLiteral("SELECT feeduid FROM Entries WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        Database::instance().execute(query);
        while (query.next()) {
            feeduids += query.value(QStringLiteral("feeduid")).toLongLong();
        }
    }
    query.finish();

    // Emit the signals to also update instantiated entry/enclosure/feed objects
    Q_EMIT entryReadStatusChanged(state, entryuids);
    if (state && SettingsManager::self()->resetPositionOnPlayed()) {
        bulkSetPlayPositions(QList<qint64>(entryuids.count(), 0), entryuids);
    }
    for (const qint64 &feeduid : std::as_const(feeduids)) {
        Q_EMIT unreadEntryCountChanged(feeduid);
    }

    // Follow-up actions in case entry is marked as read
    if (state) {
        // 1) Remove item from queue (will also automatically 2) unset the new status)
        bulkQueueStatus(false, entryuids);

        // 5) Delete episode if that setting is set
        if (SettingsManager::self()->autoDeleteOnPlayed() == 1) {
            QList<qint64> deleteEntryuids;

            // do not delete favorites if keepFavorites is set
            if (SettingsManager::self()->keepFavorites()) {
                query.prepare(QStringLiteral("SELECT favorite FROM Entries WHERE entryuid=:entryuid;"));
                for (const qint64 &entryuid : std::as_const(entryuids)) {
                    query.bindValue(QStringLiteral(":entryuid"), entryuid);
                    Database::instance().execute(query);
                    while (query.next()) {
                        if (!query.value(QStringLiteral("favorite")).toBool()) {
                            deleteEntryuids += entryuid;
                        }
                    }
                }
                query.finish();
            } else {
                deleteEntryuids = entryuids;
            }

            bulkDeleteEnclosures(deleteEntryuids);
        }

        // 6) Log a sync action to sync this state with (gpodder) server
        Sync::instance().storePlayedEpisodeActions(entryuids);
    }

    // if settings allow, upload these changes immediately to sync servers
    if (state) {
        Sync::instance().doQuickSync();
    }
}

void DataManager::bulkMarkNewByIndex(bool state, const QModelIndexList &list) const
{
    bulkMarkNew(state, getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkMarkNew(bool state, const QList<qint64> &entryuids) const
{
    QSet<qint64> feeduids;

    Database::instance().transaction();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE Entries SET new=:new WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        query.bindValue(QStringLiteral(":new"), state);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    query.prepare(QStringLiteral("SELECT feeduid FROM Entries WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        Database::instance().execute(query);
        while (query.next()) {
            feeduids += query.value(QStringLiteral("feeduid")).toLongLong();
        }
    }

    Q_EMIT entryNewStatusChanged(state, entryuids);
    for (const qint64 &feeduid : std::as_const(feeduids)) {
        Q_EMIT newEntryCountChanged(feeduid);
    }
}

void DataManager::bulkMarkFavoriteByIndex(bool state, const QModelIndexList &list) const
{
    bulkMarkFavorite(state, getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkMarkFavorite(bool state, const QList<qint64> &entryuids) const
{
    QSet<qint64> feeduids;

    Database::instance().transaction();
    QSqlQuery query;
    query.prepare(QStringLiteral("UPDATE Entries SET favorite=:favorite WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        query.bindValue(QStringLiteral(":favorite"), state);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    query.prepare(QStringLiteral("SELECT feeduid FROM Entries WHERE entryuid=:entryuid;"));
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        Database::instance().execute(query);
        while (query.next()) {
            feeduids += query.value(QStringLiteral("feeduid")).toLongLong();
        }
    }

    Q_EMIT entryFavoriteStatusChanged(state, entryuids);
    for (const qint64 &feeduid : std::as_const(feeduids)) {
        Q_EMIT favoriteEntryCountChanged(feeduid);
    }
}

void DataManager::bulkQueueStatusByIndex(bool state, const QModelIndexList &list) const
{
    bulkQueueStatus(state, getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkQueueStatus(bool state, const QList<qint64> &entryuids) const
{
    if (state) { // i.e. add to queue
        QueueModel::instance().addToQueue(entryuids);

        // Follow-up action: set entry to unread
        bulkMarkRead(false, entryuids);

    } else { // i.e. remove from queue
        QueueModel::instance().removeFromQueue(entryuids);

        // Unset "new" state
        bulkMarkNew(false, entryuids);
    }

    Q_EMIT entryQueueStatusChanged(state, entryuids);
}

void DataManager::bulkDownloadEnclosuresByIndex(const QModelIndexList &list) const
{
    bulkDownloadEnclosures(getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkDownloadEnclosures(const QList<qint64> &entryuids) const
{
    bulkQueueStatus(true, entryuids);
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        Fetcher::instance().downloadEnclosure(entryuid);
    }
}

void DataManager::bulkCancelDownloadEnclosuresByIndex(const QModelIndexList &list) const
{
    bulkCancelDownloadEnclosures(getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkCancelDownloadEnclosures(const QList<qint64> &entryuids) const
{
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        Fetcher::instance().cancelEnclosureDownload(entryuid);
    }
}

void DataManager::bulkDeleteEnclosuresByIndex(const QModelIndexList &list) const
{
    bulkDeleteEnclosures(getEntryuidsFromModelIndexList(list));
}

void DataManager::bulkDeleteEnclosures(const QList<qint64> &entryuids) const
{
    QSqlQuery query;
    query.prepare(
        QStringLiteral("SELECT Entries.title, Enclosures.url, Enclosures.downloaded, Feeds.dirname FROM Entries JOIN Feeds ON Feeds.feeduid=Entries.feeduid "
                       "JOIN Enclosures ON "
                       "Enclosures.entryuid=Entries.entryuid WHERE Entries.entryuid=:entryuid;"));
    QHash<qint64, QString> filesToBeDeleted;
    for (const qint64 &entryuid : std::as_const(entryuids)) {
        query.bindValue(QStringLiteral(":entryuid"), entryuid);
        Database::instance().execute(query);
        while (query.next()) { // Only check the first enclosure
            const DataTypes::EnclosureStatus enclosureStatus = DataTypes::dbToStatus(query.value(QStringLiteral("Enclosures.downloaded")).toInt());
            const QString enclosureUrl = query.value(QStringLiteral("Enclosures.url")).toString();
            const QString entryTitle = query.value(QStringLiteral("Entries.title")).toString();
            const QString feedDirName = query.value(QStringLiteral("Feeds.dirname")).toString();
            const QString enclosurePath = StorageManager::enclosurePath(entryTitle, enclosureUrl, feedDirName);
            if (enclosureStatus == DataTypes::EnclosureStatus::Downloading) {
                Fetcher::instance().cancelEnclosureDownload(entryuid);
            }
            if (QFileInfo::exists(enclosurePath)) {
                filesToBeDeleted[entryuid] = enclosurePath;
            }
            // remove associated cached images if present
            QString cachedpath = StorageManager::imagePath(enclosureUrl);
            if (QFileInfo::exists(cachedpath)) {
                if (QFileInfo(cachedpath).size() != 0) {
                    QFile::remove(cachedpath);
                }
            }
        }
    }

    // If file disappeared unexpectedly, then still change status to downloadable
    // Doing this before the actual deletion to give the AudioManager a chance to
    // unload the file first; this is done through the enclosureStatusesChanged
    // signal
    DataManager::instance().bulkSetEnclosureStatuses(QList<DataTypes::EnclosureStatus>(filesToBeDeleted.size(), DataTypes::EnclosureStatus::Downloadable),
                                                     filesToBeDeleted.keys());

    for (auto [entryuid, enclosurePath] : filesToBeDeleted.asKeyValueRange()) {
        qCDebug(kastsDataManager) << "Trying to delete enclosure file" << enclosurePath << "for entryuid" << entryuid;
        QFile::remove(enclosurePath);
    }
}

void DataManager::bulkSetPlayPositions(const QList<qint64> &playPositions, const QList<qint64> &entryuids) const
{
    Q_ASSERT(playPositions.count() == entryuids.count());

    QSqlQuery query;
    Database::instance().transaction();
    // TODO: switch to saving the position on the entry?
    query.prepare(QStringLiteral("UPDATE Entries SET playposition=:playposition WHERE entryuid=:entryuid;"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        query.bindValue(QStringLiteral(":playposition"), playPositions[i]);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    qCDebug(kastsDataManager) << "Set and saved playpositions for entries:" << entryuids << ", positions:" << playPositions;
    Q_EMIT entryPlayPositionsChanged(playPositions, entryuids);

    // Also store position change to make sure that it can be synced to
    // e.g. gpodder
    Sync::instance().storePlayEpisodeActions(entryuids, playPositions, playPositions);
}

void DataManager::bulkSetEnclosureDurations(const QList<qint64> &durations, const QList<qint64> &entryuids) const
{
    Q_ASSERT(durations.count() == entryuids.count());

    QList<qint64> changed_durations, changed_entryuids;
    // First check the database
    QSqlQuery query;
    query.prepare(
        QStringLiteral("SELECT duration FROM Enclosures WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type LIKE '%video%') ORDER BY enclosureuid;"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        Database::instance().execute(query);
        if (query.next()) {
            if (query.value(QStringLiteral("duration")).toLongLong() != durations[i]) {
                changed_durations += durations[i];
                changed_entryuids += entryuids[i];
            }
        }
    }

    // also save to database
    Database::instance().transaction();
    query.prepare(QStringLiteral("UPDATE Enclosures SET duration=:duration WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type LIKE '%video%');"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        query.bindValue(QStringLiteral(":duration"), durations[i]);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    if (changed_entryuids.size() > 0) {
        qCDebug(kastsDataManager) << "Updated entry durations for entries:" << changed_entryuids << ", durations:" << changed_durations;
        Q_EMIT enclosureDurationsChanged(changed_durations, changed_entryuids);
    }
}

void DataManager::bulkSetEnclosureSizes(const QList<qint64> &sizes, const QList<qint64> &entryuids) const
{
    Q_ASSERT(sizes.count() == entryuids.count());

    QList<qint64> changed_sizes, changed_entryuids;
    // First check the database
    QSqlQuery query;
    query.prepare(
        QStringLiteral("SELECT size FROM Enclosures WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type LIKE '%video%') ORDER BY enclosureuid;"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        Database::instance().execute(query);
        if (query.next()) {
            if (query.value(QStringLiteral("size")).toLongLong() != sizes[i]) {
                changed_sizes += sizes[i];
                changed_entryuids += entryuids[i];
            }
        }
    }

    // also save to database
    Database::instance().transaction();
    query.prepare(QStringLiteral("UPDATE Enclosures SET size=:size WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type LIKE '%video%');"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        query.bindValue(QStringLiteral(":size"), sizes[i]);
        Database::instance().execute(query);
    }
    Database::instance().commit();

    if (changed_entryuids.size() > 0) {
        qCDebug(kastsDataManager) << "Updated entry enclosure sizes for entries:" << changed_entryuids << ", sizes:" << changed_sizes;
        Q_EMIT enclosureSizesChanged(changed_sizes, changed_entryuids);
    }
}

void DataManager::bulkSetEnclosureStatuses(const QList<DataTypes::EnclosureStatus> &statuses, const QList<qint64> &entryuids) const
{
    Q_ASSERT(statuses.count() == entryuids.count());

    QList<DataTypes::EnclosureStatus> changed_statuses;
    QList<qint64> changed_entryuids;
    // First check the database
    QSqlQuery query;
    query.prepare(
        QStringLiteral("SELECT downloaded FROM Enclosures WHERE entryuid=:entryuid AND (Enclosures.type LIKE '%audio%' OR Enclosures.type LIKE '%video%') "
                       "ORDER BY Enclosures.enclosureuid;"));
    for (qint64 i = 0; i < entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        Database::instance().execute(query);
        if (query.next()) {
            if (DataTypes::dbToStatus(query.value(QStringLiteral("downloaded")).toInt()) != statuses[i]) {
                changed_statuses += statuses[i];
                changed_entryuids += entryuids[i];
            }
        }
    }
    query.finish();

    Database::instance().transaction();
    query.prepare(
        QStringLiteral("UPDATE Enclosures SET downloaded=:downloaded, downloaddate=:downloaddate WHERE entryuid=:entryuid AND (type LIKE '%audio%' OR type "
                       "LIKE '%video%');"));
    for (qint64 i = 0; i < changed_entryuids.count(); ++i) {
        query.bindValue(QStringLiteral(":entryuid"), changed_entryuids[i]);
        query.bindValue(QStringLiteral(":downloaded"), DataTypes::statusToDb(changed_statuses[i]));
        query.bindValue(QStringLiteral(":downloaddate"),
                        (changed_statuses[i] == DataTypes::EnclosureStatus::Downloaded ? QDateTime::currentSecsSinceEpoch() : 0));
        Database::instance().execute(query);
    }
    Database::instance().commit();

    if (changed_entryuids.size() > 0) {
        qCDebug(kastsDataManager) << "Updated entry enclosure statuses for entries:" << changed_entryuids << ", statuses:" << changed_statuses;
        Q_EMIT enclosureStatusesChanged(changed_statuses, changed_entryuids);
    }
}

QList<qint64> DataManager::getEntryuidsFromModelIndexList(const QModelIndexList &list) const
{
    QList<qint64> entryuids;
    for (const QModelIndex &index : std::as_const(list)) {
        entryuids += index.data(AbstractEpisodeModel::Roles::EntryuidRole).value<qint64>();
    }
    qCDebug(kastsDataManager) << "Entryuids of selection:" << entryuids;
    return entryuids;
}

QString DataManager::cleanUrl(const QString &url) const
{
    // this is a method to create a "canonical" version of a podcast url which
    // would account for some common cases where the URL is different but is
    // actually pointing to the same data.  Currently covering:
    // - http vs https (scheme is actually removed altogether!)
    // - encoded vs non-encoded URLs
    return QUrl(url).authority() + QUrl(url).path(QUrl::FullyDecoded)
        + (QUrl(url).hasQuery() ? QStringLiteral("?") + QUrl(url).query(QUrl::FullyDecoded) : QString());
}

QList<QList<qint64>> DataManager::findEntryuids(const QStringList &ids, const QStringList &enclosureUrls) const
{
    // We try to find the id for the entry based on either the GUID
    // or the episode download URL.  We also try to match with a percent-
    // decoded version of the URL.
    // There can be several hits (e.g. different entries pointing to the
    // same download URL; we add all of them to make sure everything's
    // consistent.
    // This method guarantees to return exactly the same amount of items as the
    // ids list, with the results in the same order. If no match is found, a
    // {0} element is returned for that index in the returned list.
    QList<QList<qint64>> entryuids;
    if (enclosureUrls.count() > 0) {
        Q_ASSERT(ids.count() == enclosureUrls.count());
    }

    // We use two different algorithms depending on how many items we have to
    // look up. For a small amount, doing queries on JOIN tables is very memory
    // efficient. But for larger amounts, this becomes very slow; then we just
    // retrieve all values and do the lookup in c++.
    if (ids.count() < 100) {
        QSqlQuery query;
        if (enclosureUrls.count() > 0) {
            query.prepare(
                QStringLiteral("SELECT Enclosures.entryuid FROM Enclosures JOIN Entries ON Entries.entryuid=Enclosures.entryuid "
                               "WHERE Enclosures.url=:url OR Enclosures.url=:decodeurl OR Entries.id=:id;"));
            for (qint64 i = 0; i < ids.count(); ++i) {
                QList<qint64> foundEntryuids;
                query.bindValue(QStringLiteral(":url"), enclosureUrls[i]);
                query.bindValue(QStringLiteral(":decodeurl"), QUrl::fromPercentEncoding(enclosureUrls[i].toUtf8()));
                query.bindValue(QStringLiteral(":id"), ids[i]);
                Database::instance().execute(query);
                if (!query.next()) {
                    qCDebug(kastsDataManager) << "cannot find episode with id:" << ids[i];
                    entryuids += QList<qint64>({0});
                    continue;
                }
                do {
                    foundEntryuids += query.value(QStringLiteral("Enclosures.entryuid")).toLongLong();
                } while (query.next());
                entryuids += foundEntryuids;
            }
        } else {
            query.prepare(QStringLiteral("SELECT entryuid FROM Entries WHERE id=:id;"));
            for (qint64 i = 0; i < ids.count(); ++i) {
                QList<qint64> foundEntryuids;
                query.bindValue(QStringLiteral(":id"), ids[i]);
                Database::instance().execute(query);
                if (!query.next()) {
                    qCDebug(kastsDataManager) << "cannot find episode with id:" << ids[i];
                    entryuids += QList<qint64>({0});
                    continue;
                }
                do {
                    foundEntryuids += query.value(QStringLiteral("entryuid")).toLongLong();
                } while (query.next());
                entryuids += foundEntryuids;
            }
        }
    } else { // ids.count() is large
        QList<qint64> db_entryuids;
        QStringList db_urls, db_ids;
        QSqlQuery query;
        query.prepare(
            QStringLiteral("SELECT Enclosures.entryuid, Enclosures.url, Entries.id FROM Enclosures JOIN Entries ON Entries.entryuid=Enclosures.entryuid;"));
        Database::instance().execute(query);
        while (query.next()) {
            db_entryuids += query.value(QStringLiteral("Enclosures.entryuid")).toLongLong();
            db_urls += query.value(QStringLiteral("Enclosures.url")).toString();
            db_ids += query.value(QStringLiteral("Entries.id")).toString();
        }
        Q_ASSERT(db_entryuids.count() == db_ids.count());
        Q_ASSERT(db_entryuids.count() == db_urls.count());

        for (qint64 i = 0; i < ids.count(); ++i) {
            QSet<qint64> matched_indices;
            matched_indices += db_ids.indexOf(ids[i]);
            if (enclosureUrls.count() > 0) {
                matched_indices += db_urls.indexOf(enclosureUrls[i]);
                matched_indices += db_urls.indexOf(QUrl::fromPercentEncoding(enclosureUrls[i].toUtf8()));
            }
            QList<qint64> foundEntryuids;
            for (const qint64 index : std::as_const(matched_indices)) {
                if (index > -1) {
                    foundEntryuids += db_entryuids[index];
                }
            }
            if (foundEntryuids.count() > 0) {
                entryuids += foundEntryuids;
                qCDebug(kastsDataManager) << "found matches for episode (fast algorithm):" << foundEntryuids;
                qCDebug(kastsDataManager) << "searched for:" << ids[i] << enclosureUrls[i];
            } else {
                entryuids += QList<qint64>({0});
                qCDebug(kastsDataManager) << "cannot find episode with id (fast algorithm):" << ids[i];
            }
        }
    }

    qCDebug(kastsDataManager) << "ids and enclosureUrls to lookup:" << ids << enclosureUrls;
    qCDebug(kastsDataManager) << "found these related entryuids:" << entryuids;
    qCDebug(kastsDataManager) << "number of ids:" << ids.count();
    qCDebug(kastsDataManager) << "number of enclosureUrls:" << enclosureUrls.count();
    qCDebug(kastsDataManager) << "number of entryuids:" << entryuids.count();
    Q_ASSERT(entryuids.count() == ids.count());
    return entryuids;
}

QList<qint64> DataManager::findFeeduids(const QStringList &urls) const
{
    QList<qint64> feeduids;
    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT feeduid FROM Feeds WHERE url=:url;"));
    for (const QString &url : std::as_const(urls)) {
        query.bindValue(QStringLiteral(":url"), url);
        Database::instance().execute(query);
        if (!query.next()) {
            feeduids.append(0);
        }
        feeduids.append(query.value(QStringLiteral("feeduid")).toLongLong());
    }
    return feeduids;
}
