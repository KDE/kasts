/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "database.h"
#include "databaselogging.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include <KLocalizedString>

#include "objectslogging.h"
#include "settingsmanager.h"

#define TRUE_OR_RETURN(x)                                                                                                                                      \
    if (!x)                                                                                                                                                    \
        return false;

Database::Database()
{
    initializeDatabase();

    qCDebug(kastsObjects) << "Database constructed" << this;
}

Database::~Database()
{
    qCDebug(kastsObjects) << "Database destructed" << this;
}

void Database::initializeDatabase()
{
    Database::openDatabase();

    if (!migrate()) {
        qCritical() << "Failed to migrate the database";
    }

    cleanup();
}

void Database::openDatabase(const QString &connectionName)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    QString databasePath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir(databasePath).mkpath(databasePath);
    db.setDatabaseName(databasePath + QStringLiteral("/") + m_dbName);
    db.open();
}

void Database::closeDatabase(const QString &connectionName)
{
    QSqlDatabase::database(connectionName).close();
    QSqlDatabase::removeDatabase(connectionName);
}

bool Database::migrate()
{
    setWalMode();

    int dbversion = version();
    if (dbversion < 1)
        TRUE_OR_RETURN(migrateTo1());
    if (dbversion < 2)
        TRUE_OR_RETURN(migrateTo2());
    if (dbversion < 3)
        TRUE_OR_RETURN(migrateTo3());
    if (dbversion < 4)
        TRUE_OR_RETURN(migrateTo4());
    if (dbversion < 5)
        TRUE_OR_RETURN(migrateTo5());
    if (dbversion < 6)
        TRUE_OR_RETURN(migrateTo6());
    if (dbversion < 7)
        TRUE_OR_RETURN(migrateTo7());
    if (dbversion < 8)
        TRUE_OR_RETURN(migrateTo8());
    if (dbversion < 9)
        TRUE_OR_RETURN(migrateTo9());
    if (dbversion < 10)
        TRUE_OR_RETURN(migrateTo10());
    if (dbversion < 11)
        TRUE_OR_RETURN(migrateTo11());
    if (dbversion < 12)
        TRUE_OR_RETURN(migrateTo12());
    if (dbversion < 13)
        TRUE_OR_RETURN(migrateTo13());
    if (dbversion < 14)
        TRUE_OR_RETURN(migrateTo14());
    if (dbversion < 15)
        TRUE_OR_RETURN(migrateTo15());
    if (dbversion < 16)
        TRUE_OR_RETURN(migrateTo16());
    if (dbversion < 17)
        TRUE_OR_RETURN(migrateTo17());
    if (dbversion < 18)
        TRUE_OR_RETURN(migrateTo18());
    if (dbversion < 19)
        TRUE_OR_RETURN(migrateTo19());
    if (dbversion > 19) {
        m_dbError = true; // This will trigger an error dialog on startup
        qCritical() << "Database version number" << dbversion
                    << "is larger than the highest version supported by the app. You've likely downgraded the app. Stopping now since continuing will lead to "
                       "corruption of the database.";
        return false;
    }

    return true;
}

bool Database::migrateTo1()
{
    qDebug() << "Migrating database to version 1";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Feeds (name TEXT, url TEXT, image TEXT, link TEXT, description TEXT, deleteAfterCount INTEGER, "
                               "deleteAfterType INTEGER, subscribed INTEGER, lastUpdated INTEGER, new BOOL, notify BOOL);")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Entries (feed TEXT, id TEXT UNIQUE, title TEXT, content TEXT, created INTEGER, updated INTEGER, "
                               "link TEXT, read bool, new bool, hasEnclosure BOOL, image TEXT);")));
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Authors (feed TEXT, id TEXT, name TEXT, uri TEXT, email TEXT);")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Enclosures (feed TEXT, id TEXT, duration INTEGER, size INTEGER, title TEXT, type TEXT, url TEXT, "
                               "playposition INTEGER, downloaded BOOL);")));
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Queue (listnr INTEGER, feed TEXT, id TEXT, playing BOOL);")));
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Errors (url TEXT, id TEXT, code INTEGER, message TEXT, date INTEGER);")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 1;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo2()
{
    qDebug() << "Migrating database to version 2";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Errors;")));
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Errors (type INTEGER, url TEXT, id TEXT, code INTEGER, message TEXT, date INTEGER);")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 2;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo3()
{
    qDebug() << "Migrating database to version 3";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Enclosurestemp (feed TEXT, id TEXT, duration INTEGER, size INTEGER, title TEXT, type TEXT, url "
                               "TEXT, playposition INTEGER, downloaded INTEGER);")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Enclosurestemp (feed, id, duration, size, title, type, url, playposition, downloaded) SELECT feed, id, duration, "
                               "size, title, type, url, playposition, downloaded FROM Enclosures;")));
    TRUE_OR_RETURN(execute(QStringLiteral("UPDATE Enclosurestemp SET downloaded=3 WHERE downloaded=1;")));
    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Enclosures;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosurestemp RENAME TO Enclosures;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 3;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo4()
{
    qDebug() << "Migrating database to version 4";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Errors;")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Errors (type INTEGER, url TEXT, id TEXT, code INTEGER, message TEXT, date INTEGER, title TEXT);")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 4;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo5()
{
    qDebug() << "Migrating database to version 5";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Chapters (feed TEXT, id TEXT, start INTEGER, title TEXT, link TEXT, image TEXT);")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 5;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo6()
{
    qDebug() << "Migrating database to version 6";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS SyncTimestamps (syncservice TEXT, timestamp INTEGER);")));
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS FeedActions (url TEXT, action TEXT, timestamp INTEGER);")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS EpisodeActions (podcast TEXT, url TEXT, id TEXT, action TEXT, started INTEGER, position INTEGER, "
                               "total INTEGER, timestamp INTEGER);")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 6;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo7()
{
    qDebug() << "Migrating database to version 7";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entries ADD COLUMN favorite BOOL DEFAULT 0;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 7;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo8()
{
    qDebug() << "Migrating database to version 8; this can take a while";

    const int maxFilenameLength = 200;
    static QRegularExpression asciiRegexp(QStringLiteral("[^a-zA-Z0-9 ._()-]"));

    QString enclosurePath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!SettingsManager::self()->storagePath().isEmpty()) {
        enclosurePath = SettingsManager::self()->storagePath().toLocalFile();
    }
    enclosurePath += QStringLiteral("/enclosures/");

    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feeds ADD COLUMN dirname TEXT;")));

    QStringList dirNameList;
    QSqlQuery query(QStringLiteral("SELECT url, name FROM Feeds;"));
    while (query.next()) {
        QString url = query.value(QStringLiteral("url")).toString();
        QString name = query.value(QStringLiteral("name")).toString();

        // Generate directory name for enclosures based on feed name
        QString dirBaseName = name.remove(asciiRegexp).simplified().left(maxFilenameLength);
        dirBaseName = dirBaseName.isEmpty() ? QStringLiteral("Noname") : dirBaseName;
        QString dirName = dirBaseName;

        // Check for duplicate names
        int numDups = 1; // Minimum to append is " (1)" if file already exists
        while (dirNameList.contains(dirName)) {
            dirName = QStringLiteral("%1 (%2)").arg(dirBaseName, QString::number(numDups));
            numDups++;
        }

        dirNameList << dirName;

        QSqlQuery writeQuery;
        writeQuery.prepare(QStringLiteral("UPDATE Feeds SET dirname=:dirname WHERE url=:url;"));
        writeQuery.bindValue(QStringLiteral(":dirname"), dirName);
        writeQuery.bindValue(QStringLiteral(":url"), url);
        TRUE_OR_RETURN(execute(writeQuery));
    }

    // Rename enclosures to new filename convention
    query.prepare(
        QStringLiteral("SELECT entry.title, enclosure.id, enclosure.url, feed.dirname FROM Enclosures enclosure JOIN Entries entry ON enclosure.id = entry.id "
                       "JOIN Feeds feed ON enclosure.feed = feed.url;"));
    TRUE_OR_RETURN(execute(query));
    while (query.next()) {
        QString queryTitle = query.value(QStringLiteral("title")).toString();
        QString queryUrl = query.value(QStringLiteral("url")).toString();
        QString feedDirName = query.value(QStringLiteral("dirname")).toString();

        // Rename any existing files with the new filename generated above
        QString legacyPath = enclosurePath + QString::fromStdString(QCryptographicHash::hash(queryUrl.toUtf8(), QCryptographicHash::Md5).toHex().toStdString());

        if (QFileInfo::exists(legacyPath) && QFileInfo(legacyPath).isFile()) {
            // Generate filename based on episode name and url hash with feedname as subdirectory
            QString enclosureFilenameBase = queryTitle.remove(asciiRegexp).simplified().left(maxFilenameLength);
            enclosureFilenameBase = enclosureFilenameBase.isEmpty() ? QStringLiteral("Noname") : enclosureFilenameBase;
            enclosureFilenameBase += QStringLiteral(".")
                + QString::fromStdString(QCryptographicHash::hash(queryUrl.toUtf8(), QCryptographicHash::Md5).toHex().toStdString()).left(6);

            QString enclosureFilenameExt = QFileInfo(QUrl::fromUserInput(queryUrl).fileName()).suffix();

            QString enclosureFilename =
                !enclosureFilenameExt.isEmpty() ? enclosureFilenameBase + QStringLiteral(".") + enclosureFilenameExt : enclosureFilenameBase;

            QString newDirPath = enclosurePath + feedDirName + QStringLiteral("/");
            QString newFilePath = newDirPath + enclosureFilename;

            QFileInfo().absoluteDir().mkpath(newDirPath);
            QFile::rename(legacyPath, newFilePath);
        }
    }

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 8;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo9()
{
    qDebug() << "Migrating database to version 9";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feeds ADD COLUMN lastHash TEXT;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 9;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo10()
{
    qDebug() << "Migrating database to version 10";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feeds ADD COLUMN filterType INTEGER DEFAULT 0;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 10;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo11()
{
    qDebug() << "Migrating database to version 11";
    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feeds ADD COLUMN sortType INTEGER DEFAULT 0;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 11;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo12()
{
    qDebug() << "Migrating database to version 12";

    // First make a backup of the database just in case migration fails.
    createBackup(QStringLiteral("v11"));

    TRUE_OR_RETURN(transaction());

    // Update Feeds table (need to recreate a new one to drop columns)
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Feedstemp ("
                               "    feeduid INTEGER PRIMARY KEY,"
                               "    name TEXT,"
                               "    url TEXT,"
                               "    image TEXT,"
                               "    link TEXT,"
                               "    description TEXT,"
                               "    subscribed INTEGER,"
                               "    lastUpdated INTEGER,"
                               "    new BOOL,"
                               "    dirname TEXT,"
                               "    lastHash TEXT,"
                               "    filterType INTEGER DEFAULT 0,"
                               "    sortType INTEGER DEFAULT 0"
                               ");")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Feedstemp ("
                               "    name,"
                               "    url,"
                               "    image,"
                               "    link,"
                               "    description,"
                               "    subscribed,"
                               "    lastUpdated,"
                               "    new,"
                               "    dirname,"
                               "    lastHash,"
                               "    filterType,"
                               "    sortType) "
                               "SELECT"
                               "    name,"
                               "    url,"
                               "    image,"
                               "    link,"
                               "    description,"
                               "    subscribed,"
                               "    lastUpdated,"
                               "    new,"
                               "    dirname,"
                               "    lastHash,"
                               "    filterType,"
                               "    sortType "
                               "FROM Feeds;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Feeds;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feedstemp RENAME TO Feeds;")));

    // Update FeedActions table
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS FeedActionstemp ("
                               "    feeduid INTEGER DEFAULT 0," // feeduid might not exist for e.g. new/deleted feeds, so we can not make this a reference
                               "    url TEXT,"
                               "    action TEXT,"
                               "    timestamp INTEGER);")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO FeedActionstemp ("
                               "    url,"
                               "    action,"
                               "    timestamp) "
                               "SELECT"
                               "    FeedActions.url,"
                               "    FeedActions.action,"
                               "    FeedActions.timestamp "
                               "FROM FeedActions;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE FeedActions;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE FeedActionstemp RENAME TO FeedActions;")));

    // Update Entries table (need to create a new one to remove UNIQUE constraint)
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Entriestemp ("
                               "    entryuid INTEGER PRIMARY KEY,"
                               "    feeduid INTEGER,"
                               "    id TEXT,"
                               "    title TEXT,"
                               "    content TEXT,"
                               "    created INTEGER,"
                               "    updated INTEGER,"
                               "    link TEXT,"
                               "    read BOOL,"
                               "    new BOOL,"
                               "    hasEnclosure BOOL,"
                               "    image TEXT,"
                               "    favorite BOOL DEFAULT 0,"
                               "    playposition INTEGER,"
                               "    FOREIGN KEY(feeduid) REFERENCES Feeds(feeduid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Entriestemp ("
                               "    feeduid,"
                               "    id,"
                               "    title,"
                               "    content,"
                               "    created,"
                               "    updated,"
                               "    link,"
                               "    read,"
                               "    new,"
                               "    hasEnclosure,"
                               "    image,"
                               "    favorite) "
                               "SELECT"
                               "    Feeds.feeduid,"
                               "    Entries.id,"
                               "    Entries.title,"
                               "    Entries.content,"
                               "    Entries.created,"
                               "    Entries.updated,"
                               "    Entries.link,"
                               "    Entries.read,"
                               "    Entries.new,"
                               "    Entries.hasEnclosure,"
                               "    Entries.image,"
                               "    Entries.favorite "
                               "FROM Entries"
                               "    JOIN Feeds ON Feeds.url = Entries.feed;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Entries;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entriestemp RENAME TO Entries;")));

    // Update EpisodeActions table
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS EpisodeActionstemp ("
                               "    entryuid INTEGER DEFAULT 0," // entryuid might not exist for e.g. new feeds, so we can not make this a reference
                               "    podcast TEXT,"
                               "    url TEXT,"
                               "    id TEXT,"
                               "    action TEXT,"
                               "    started INTEGER,"
                               "    position INTEGER,"
                               "    total INTEGER,"
                               "    timestamp INTEGER);")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO EpisodeActionstemp ("
                               "    podcast,"
                               "    url,"
                               "    id,"
                               "    action,"
                               "    started,"
                               "    position,"
                               "    total,"
                               "    timestamp) "
                               "SELECT"
                               "    EpisodeActions.podcast,"
                               "    EpisodeActions.url,"
                               "    EpisodeActions.id,"
                               "    EpisodeActions.action,"
                               "    EpisodeActions.started,"
                               "    EpisodeActions.position,"
                               "    EpisodeActions.total,"
                               "    EpisodeActions.timestamp "
                               "FROM EpisodeActions;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE EpisodeActions;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE EpisodeActionstemp RENAME TO EpisodeActions;")));

    // Update Enclosures table (need to drop columns)
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Enclosurestemp ("
                               "    enclosureuid INTEGER PRIMARY KEY,"
                               "    entryuid INTEGER,"
                               "    feeduid INTEGER,"
                               "    url TEXT, "
                               "    duration INTEGER,"
                               "    size INTEGER,"
                               "    type TEXT,"
                               "    playposition INTEGER,"
                               "    downloaded INTEGER,"
                               "    FOREIGN KEY(entryuid) REFERENCES Entries(entryuid),"
                               "    FOREIGN KEY(feeduid) REFERENCES Feeds(feeduid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Enclosurestemp ("
                               "    entryuid,"
                               "    feeduid,"
                               "    url,"
                               "    duration,"
                               "    size,"
                               "    type,"
                               "    playposition,"
                               "    downloaded) "
                               "SELECT"
                               "    Entries.entryuid,"
                               "    Entries.feeduid,"
                               "    Enclosures.url,"
                               "    Enclosures.duration,"
                               "    Enclosures.size,"
                               "    Enclosures.type,"
                               "    Enclosures.playposition,"
                               "    Enclosures.downloaded "
                               "FROM Enclosures"
                               "    JOIN Entries ON Entries.id = Enclosures.id;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Enclosures;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosurestemp RENAME TO Enclosures;")));

    // We will enable the deletion of old enclosures, so we have to make sure that we don't lose any playpositions
    TRUE_OR_RETURN(
        execute(QStringLiteral("UPDATE Enclosures SET playposition=multEnclosure.playmax FROM (SELECT Enclosures.entryuid, MAX(Enclosures.playposition) AS "
                               "playmax FROM Enclosures GROUP "
                               "BY Enclosures.entryuid HAVING Count(*)>1) AS multEnclosure WHERE multEnclosure.entryuid = Enclosures.entryuid;")));
    TRUE_OR_RETURN(execute(
        QStringLiteral("UPDATE Entries SET playposition=multEnclosure.playmax FROM (SELECT Entries.entryuid, MAX(Enclosures.playposition) as playmax FROM "
                       "Entries JOIN Enclosures ON Enclosures.entryuid=Entries.entryuid GROUP BY Enclosures.entryuid) as multEnclosure WHERE "
                       "multEnclosure.entryuid = Entries.entryuid;")));

    // Update Chapters table
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Chapterstemp ("
                               "    entryuid INTEGER,"
                               "    start INTEGER,"
                               "    title TEXT,"
                               "    link TEXT,"
                               "    image TEXT,"
                               "    FOREIGN KEY(entryuid) REFERENCES Entries(entryuid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Chapterstemp ("
                               "    entryuid,"
                               "    start,"
                               "    title,"
                               "    link,"
                               "    image) "
                               "SELECT"
                               "    Entries.entryuid,"
                               "    Chapters.start,"
                               "    Chapters.title,"
                               "    Chapters.link,"
                               "    Chapters.image "
                               "FROM Chapters"
                               "    JOIN Entries ON Entries.id = Chapters.id;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Chapters;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Chapterstemp RENAME TO Chapters;")));

    // Update Queue table
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Queuetemp ("
                               "    listnr INTEGER,"
                               "    entryuid INTEGER,"
                               "    playing BOOL,"
                               "    FOREIGN KEY(entryuid) REFERENCES Entries(entryuid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Queuetemp ("
                               "    listnr,"
                               "    entryuid,"
                               "    playing) "
                               "SELECT"
                               "    Queue.listnr,"
                               "    Entries.entryuid,"
                               "    Queue.playing "
                               "FROM Queue"
                               "    JOIN Entries ON Entries.id = Queue.id;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Queue;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Queuetemp RENAME TO Queue;")));

    // Split Authors table into FeedAuthors and EntryAuthors
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE FeedAuthors ("
                               "    feeduid INTEGER,"
                               "    name TEXT,"
                               "    email TEXT,"
                               "    FOREIGN KEY(feeduid) REFERENCES Feeds(feeduid));")));
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE EntryAuthors ("
                               "    entryuid INTEGER,"
                               "    name TEXT,"
                               "    email TEXT,"
                               "    FOREIGN KEY(entryuid) REFERENCES Entries(entryuid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO FeedAuthors ("
                               "    feeduid,"
                               "    name,"
                               "    email) "
                               "SELECT"
                               "    Feeds.feeduid,"
                               "    Authors.name,"
                               "    Authors.email "
                               "FROM Authors"
                               "    JOIN Feeds ON Feeds.url = Authors.feed "
                               "WHERE"
                               "    Authors.id IS NULL OR Authors.id = '';")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO EntryAuthors ("
                               "    entryuid,"
                               "    name,"
                               "    email) "
                               "SELECT"
                               "    Entries.entryuid,"
                               "    Authors.name,"
                               "    Authors.email "
                               "FROM Authors"
                               "    JOIN Entries ON Entries.id = Authors.id "
                               "WHERE"
                               "    Authors.id IS NOT NULL AND Authors.id != '';")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Authors;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 12;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo13()
{
    qDebug() << "Migrating database to version 13";

    // No backup needed, because version 12 was never released

    TRUE_OR_RETURN(transaction());
    // Update EpisodeActions table
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS EpisodeActionstemp ("
                               "    entryuid INTEGER DEFAULT 0," // entryuid might not exist for e.g. new feeds, so we can not make this a reference
                               "    feeduid INTEGER DEFAULT 0," // feeduid might not exist for e.g. new feeds, so we can not make this a reference
                               "    podcast TEXT,"
                               "    url TEXT,"
                               "    id TEXT,"
                               "    action TEXT,"
                               "    started INTEGER,"
                               "    position INTEGER,"
                               "    total INTEGER,"
                               "    durationdb INTEGER,"
                               "    timestamp INTEGER);")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO EpisodeActionstemp ("
                               "    entryuid,"
                               "    feeduid,"
                               "    podcast,"
                               "    url,"
                               "    id,"
                               "    action,"
                               "    started,"
                               "    position,"
                               "    total,"
                               "    durationdb,"
                               "    timestamp) "
                               "SELECT"
                               "    Entries.entryuid,"
                               "    Entries.feeduid,"
                               "    EpisodeActions.podcast,"
                               "    EpisodeActions.url,"
                               "    EpisodeActions.id,"
                               "    EpisodeActions.action,"
                               "    EpisodeActions.started,"
                               "    EpisodeActions.position,"
                               "    EpisodeActions.total,"
                               "    Enclosures.duration,"
                               "    EpisodeActions.timestamp "
                               "FROM EpisodeActions"
                               "    JOIN Entries ON Entries.id = EpisodeActions.id"
                               "    JOIN Enclosures ON Enclosures.url = EpisodeActions.url;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE EpisodeActions;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE EpisodeActionstemp RENAME TO EpisodeActions;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 13;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo14()
{
    qDebug() << "Migrating database to version 14";

    // No backup needed, because version 13 was never released

    TRUE_OR_RETURN(transaction());
    // Because of a mistake in the original schema 12, the downloaded column might
    // still be of type BOOL; we correct it for the instances that might have
    // already gone through this migration
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosures RENAME COLUMN downloaded TO olddownloaded;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosures ADD COLUMN downloaded INTEGER;")));
    TRUE_OR_RETURN(execute(QStringLiteral("UPDATE Enclosures SET downloaded=olddownloaded;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosures DROP COLUMN olddownloaded;")));

    TRUE_OR_RETURN(execute(QStringLiteral("UPDATE Enclosures SET downloaded=4 WHERE downloaded=3;")));
    TRUE_OR_RETURN(execute(QStringLiteral("UPDATE Enclosures SET downloaded=3 WHERE downloaded=2;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 14;")));
    TRUE_OR_RETURN(commit());
    return true;
}

bool Database::migrateTo15()
{
    qDebug() << "Migrating database to version 15";

    // no backup needed since we only add one extra column

    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entries ADD COLUMN removed BOOL DEFAULT 0;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 15;")));
    TRUE_OR_RETURN(commit());

    // Update the hasEnclosure field in case there are no enclosures in the
    // database that are linked to that entryuid. This shouldn't happen, but
    // if it does, then it will mess up the app.  (Also see BUG 519232)
    TRUE_OR_RETURN(execute(
        QStringLiteral("UPDATE Entries SET hasEnclosure = 0 WHERE NOT EXISTS (SELECT 1 FROM Enclosures WHERE Entries.entryuid = Enclosures.entryuid);")));

    // Wipe the hashes for feed updates on app startup.
    // This is mainly done to mitigate the side effects of BUG 519232, and
    // should probably be removed in the future in favour of a "force update"
    // button
    TRUE_OR_RETURN(execute(QStringLiteral("UPDATE Feeds SET lastHash = NULL;")));

    return true;
}

bool Database::migrateTo16()
{
    qDebug() << "Migrating database to version 16";

    // no backup needed since we only add one extra column

    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Errorstemp (type INTEGER, message TEXT, date INTEGER);")));
    TRUE_OR_RETURN(execute(QStringLiteral("INSERT INTO Errorstemp (type, message, date) SELECT type, concat(message, '; ', title), date FROM Errors;")));
    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Errors;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Errorstemp RENAME TO Errors;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 16;")));
    TRUE_OR_RETURN(commit());

    return true;
}

bool Database::migrateTo17()
{
    qDebug() << "Migrating database to version 17";

    // First make a backup of the database just in case migration fails.
    createBackup(QStringLiteral("v16"));

    // drop hasEnclosure column on Entries
    TRUE_OR_RETURN(transaction());

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA foreign_keys=OFF;")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Entriestemp ("
                               "    entryuid INTEGER PRIMARY KEY,"
                               "    feeduid INTEGER,"
                               "    id TEXT,"
                               "    title TEXT,"
                               "    content TEXT,"
                               "    created INTEGER,"
                               "    updated INTEGER,"
                               "    link TEXT,"
                               "    read BOOL,"
                               "    new BOOL,"
                               "    image TEXT,"
                               "    favorite BOOL DEFAULT 0,"
                               "    playposition INTEGER,"
                               "    removed BOOL DEFAULT 0,"
                               "    FOREIGN KEY(feeduid) REFERENCES Feeds(feeduid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Entriestemp ("
                               "    entryuid,"
                               "    feeduid,"
                               "    id,"
                               "    title,"
                               "    content,"
                               "    created,"
                               "    updated,"
                               "    link,"
                               "    read,"
                               "    new,"
                               "    image,"
                               "    favorite,"
                               "    playposition,"
                               "    removed) "
                               "SELECT "
                               "    Entries.entryuid, "
                               "    feeduid, "
                               "    id, "
                               "    title, "
                               "    content, "
                               "    created, "
                               "    updated, "
                               "    link, "
                               "    read, "
                               "    new, "
                               "    image, "
                               "    favorite, "
                               "    multEnclosure.playmax, "
                               "    removed "
                               "FROM Entries "
                               "    JOIN (SELECT Entries.entryuid, MAX(Enclosures.playposition) as playmax "
                               "        FROM Entries JOIN Enclosures ON Enclosures.entryuid=Entries.entryuid "
                               "            GROUP BY Enclosures.entryuid) multEnclosure "
                               "    ON multEnclosure.entryuid = Entries.entryuid;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Entries;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entriestemp RENAME TO Entries;")));

    // drop playposition column on Enclosures
    TRUE_OR_RETURN(
        execute(QStringLiteral("CREATE TABLE IF NOT EXISTS Enclosurestemp ("
                               "    enclosureuid INTEGER PRIMARY KEY,"
                               "    entryuid INTEGER,"
                               "    feeduid INTEGER,"
                               "    url TEXT, "
                               "    duration INTEGER,"
                               "    size INTEGER,"
                               "    type TEXT,"
                               "    downloaded INTEGER,"
                               "    FOREIGN KEY(entryuid) REFERENCES Entries(entryuid),"
                               "    FOREIGN KEY(feeduid) REFERENCES Feeds(feeduid));")));

    TRUE_OR_RETURN(
        execute(QStringLiteral("INSERT INTO Enclosurestemp ("
                               "    enclosureuid,"
                               "    entryuid,"
                               "    feeduid,"
                               "    url,"
                               "    duration,"
                               "    size,"
                               "    type,"
                               "    downloaded) "
                               "SELECT"
                               "    enclosureuid,"
                               "    entryuid,"
                               "    feeduid,"
                               "    url,"
                               "    duration,"
                               "    size,"
                               "    type,"
                               "    downloaded "
                               "FROM Enclosures;")));

    TRUE_OR_RETURN(execute(QStringLiteral("DROP TABLE Enclosures;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosurestemp RENAME TO Enclosures;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA foreign_key_check;")));
    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA foreign_keys=ON;")));

    // clean up EntryAuthors
    TRUE_OR_RETURN(execute(QStringLiteral("DELETE FROM EntryAuthors WHERE (name IS NULL OR trim(name) = '') AND (email IS NULL OR trim(email) = '');")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 17;")));
    TRUE_OR_RETURN(commit());

    return true;
}

bool Database::migrateTo18()
{
    qDebug() << "Migrating database to version 18";

    createBackup(QStringLiteral("v17"));

    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Feeds ADD COLUMN archived BOOL DEFAULT 0;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entries ADD COLUMN playedtime INTEGER DEFAULT 0;")));
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Entries ADD COLUMN lastplayeddate INTEGER DEFAULT 0;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 18;")));
    TRUE_OR_RETURN(commit());

    return true;
}

bool Database::migrateTo19()
{
    qDebug() << "Migrating database to version 19";

    // no backup needed; just adding one more column

    TRUE_OR_RETURN(transaction());
    TRUE_OR_RETURN(execute(QStringLiteral("ALTER TABLE Enclosures ADD COLUMN downloaddate INTEGER DEFAULT 0;")));

    TRUE_OR_RETURN(execute(QStringLiteral("PRAGMA user_version = 19;")));
    TRUE_OR_RETURN(commit());

    return true;
}

bool Database::execute(const QString &queryString)
{
    QSqlQuery q;
    q.prepare(queryString);
    return execute(q);
}

bool Database::execute(QSqlQuery &query)
{
    bool state = executeThread(query);

    if (!state) {
        Q_EMIT Database::instance().error(ErrorLogModel::Type::Database,
                                          i18nc("Database error message combining the error description (%1) and the DB query string (%2)",
                                                "%1: %2",
                                                query.lastError().text(),
                                                query.lastQuery()));
    }

    return state;
}

bool Database::transaction()
{
    // use raw sqlite query to benefit from automatic retries on execute
    QSqlQuery query;
    query.prepare(QStringLiteral("BEGIN IMMEDIATE TRANSACTION;"));
    return execute(query);
}

bool Database::commit()
{
    // use raw sqlite query to benefit from automatic retries on execute
    QSqlQuery query;
    query.prepare(QStringLiteral("COMMIT TRANSACTION;"));
    return execute(query);
}

bool Database::executeThread(QSqlQuery &query)
{
    int retries = 0;

    // NOTE that this will execute the query on the database that was specified
    // when the QSqlQuery was created.  There is no way to change that later on.
    while (!query.exec()) {
        // only retry if it failed due to the db being locked, see bug 500697
        if ((query.lastError().nativeErrorCode() == QStringLiteral("5") || query.lastError().nativeErrorCode() == QStringLiteral("517"))
            && retries < m_maxRetries) {
            retries++;
            qCDebug(kastsDatabase) << "Failed to execute SQL Query; retrying (attempt" << retries << " of" << m_maxRetries << ")";
            qCDebug(kastsDatabase) << query.lastQuery();
            qCDebug(kastsDatabase) << query.lastError();
            QThread::usleep(retries * m_timeout + QRandomGenerator::global()->bounded(-m_timeoutRandomness, m_timeoutRandomness));
        } else {
            qCDebug(kastsDatabase) << "Failed to execute SQL Query";
            qCDebug(kastsDatabase) << query.lastQuery();
            qCDebug(kastsDatabase) << query.lastError();
            return false;
        }
    }
    return true;
}

void Database::createBackup(const QString &suffix)
{
    QString databaseFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/") + m_dbName;
    QString databaseBackupFile = databaseFile + QStringLiteral(".") + suffix;

    if (QFile::exists(databaseFile)) {
        if (QFile::copy(databaseFile, databaseBackupFile)) {
            qDebug() << "Created backup of database:" << databaseBackupFile;
        } else {
            qDebug() << "Unable to create backup of database before migration";
        }
    }
}

QStringList Database::availableBackups() const
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .entryList({m_dbName + QStringLiteral(".*")}, QDir::Files | QDir::NoDotAndDotDot, QDir::Time | QDir::Reversed);
}

bool Database::revertToBackup(const QString backupDbFile)
{
    QString backupDatabaseFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/") + backupDbFile;
    QString databaseFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/") + m_dbName;
    QString corruptedDatabaseFile = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/") + QStringLiteral("-corrupted")
        + m_dbName + QStringLiteral(".v") + QString::number(version());

    closeDatabase();

    if (QFile::exists(backupDatabaseFile)) {
        if (QFile::exists(corruptedDatabaseFile)) {
            QFile::remove(corruptedDatabaseFile);
        }
        if (QFile::rename(databaseFile, corruptedDatabaseFile) && QFile::copy(backupDatabaseFile, databaseFile)) {
            qDebug() << "Restored backup database:" << backupDatabaseFile;
        } else {
            qDebug() << "Unable to restore backup database:" << backupDatabaseFile;
            qDebug() << QFile::copy(backupDatabaseFile, databaseFile);
            return false;
        }
    } else {
        return false;
    }

    initializeDatabase();

    return true;
}

int Database::version()
{
    QSqlQuery query;
    query.prepare(QStringLiteral("PRAGMA user_version;"));
    execute(query);
    if (query.next()) {
        bool ok;
        int value = query.value(0).toInt(&ok);
        qDebug() << "Database version" << value;
        if (ok)
            return value;
    } else {
        qCritical() << "Failed to check database version";
    }
    return -1;
}

bool Database::dbError() const
{
    return m_dbError;
}

void Database::setWalMode()
{
    bool ok = false;
    QSqlQuery query;
    query.prepare(QStringLiteral("PRAGMA journal_mode;"));
    execute(query);
    if (query.next()) {
        ok = (query.value(0).toString() == QStringLiteral("wal"));
    }

    if (!ok) {
        query.prepare(QStringLiteral("PRAGMA journal_mode=WAL;"));
        execute(query);
        if (query.next()) {
            ok = (query.value(0).toString() == QStringLiteral("wal"));
        }
        qDebug() << "Activating WAL mode on database:" << (ok ? "ok" : "not ok!");
    }
}

void Database::cleanup()
{
    // Delete rows with empty feed urls, as this should never happen, but could
    // occur when something goes wrong (like a crash) when trying to add a new
    // feed
    QSqlQuery query;
    query.prepare(QStringLiteral("DELETE FROM Feeds WHERE url is NULL or url='';"));
    execute(query);
    query.finish();

    // Remove items from the queue that don't match existing entries
    transaction();
    query.prepare(QStringLiteral("DELETE FROM Queue WHERE NOT EXISTS(SELECT 1 FROM Entries WHERE Entries.entryuid = Queue.entryuid);"));
    execute(query);
    commit();
    query.finish();

    // Remove duplicate items from the queue
    transaction();
    query.prepare(QStringLiteral("DELETE FROM Queue WHERE listnr NOT IN (SELECT MIN(listnr) FROM Queue GROUP BY entryuid);"));
    execute(query);
    commit();
    query.finish();

    // Renumber the queue in case there are now holes in the numbering scheme
    QList<qint64> entryuids;
    query.prepare(QStringLiteral("SELECT * FROM Queue ORDER BY listnr;"));
    execute(query);
    while (query.next()) {
        entryuids += query.value(QStringLiteral("entryuid")).toLongLong();
    }
    query.finish();
    transaction();
    query.prepare(QStringLiteral("UPDATE Queue SET listnr=:i WHERE entryuid=:entryuid;"));
    for (int i = 0; i < entryuids.count(); i++) {
        query.bindValue(QStringLiteral(":i"), i);
        query.bindValue(QStringLiteral(":entryuid"), entryuids[i]);
        execute(query);
    }
    commit();
    query.finish();
}
