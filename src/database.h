/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSqlQuery>
#include <QString>

#include "models/errorlogmodel.h"

class Database : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int version READ version CONSTANT)
    Q_PROPERTY(bool dbError READ dbError CONSTANT)
    Q_PROPERTY(QStringList availableBackups READ availableBackups CONSTANT)

public:
    static Database &instance()
    {
        static Database _instance;
        return _instance;
    }
    static Database *create(QQmlEngine *engine, QJSEngine *)
    {
        engine->setObjectOwnership(&instance(), QQmlEngine::CppOwnership);
        return &instance();
    }
    ~Database();

    static void openDatabase(const QString &connectionName = QLatin1String(QSqlDatabase::defaultConnection));
    static void closeDatabase(const QString &connectionName = QLatin1String(QSqlDatabase::defaultConnection));

    bool execute(QSqlQuery &query);
    bool transaction();
    bool commit();

    // to be used in separate threads; error reporting has to be done manually in thread!
    static bool executeThread(QSqlQuery &query);

    int version();
    bool dbError() const;
    QStringList availableBackups() const;

    Q_INVOKABLE bool revertToBackup(const QString backupDbFile);

Q_SIGNALS:
    void error(ErrorLogModel::Type type, const QString &message);

private:
    Database();
    void initializeDatabase();

    bool execute(const QString &queryString);

    bool migrate();
    bool migrateTo1();
    bool migrateTo2();
    bool migrateTo3();
    bool migrateTo4();
    bool migrateTo5();
    bool migrateTo6();
    bool migrateTo7();
    bool migrateTo8();
    bool migrateTo9();
    bool migrateTo10();
    bool migrateTo11();
    bool migrateTo12();
    bool migrateTo13();
    bool migrateTo14();
    bool migrateTo15();
    bool migrateTo16();
    bool migrateTo17();
    bool migrateTo18();
    bool migrateTo19();

    void createBackup(const QString &suffix);
    void cleanup();
    void setWalMode();

    bool m_dbError = false;

    inline static const int m_timeout = 500000; // retry timeout for db retries in microseconds
    inline static const int m_timeoutRandomness = 100000; // some randomness on top of retry interval
    inline static const int m_maxRetries = 5; // maximum amount of db retries
    inline static const QString m_dbName = QStringLiteral("database.db3");
};
