/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "fetcher.h"
#include "fetcherlogging.h"

#include <KLocalizedString>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QTime>
#include <QTimer>

#include "database.h"
#include "datatypes.h"
#include "models/errorlogmodel.h"
#include "networkconnectionmanager.h"
#include "objectslogging.h"
#include "settingsmanager.h"
#include "storagemanager.h"
#include "sync/sync.h"
#include "utils/fetchfeedsjob.h"

Fetcher::Fetcher()
{
    connect(this, &Fetcher::error, &ErrorLogModel::instance(), &ErrorLogModel::monitorErrorMessages);

    m_updateProgress = -1;
    m_updateTotal = -1;
    m_updating = false;

    m_manager = new NetworkAccessManager(NetworkAccessManager::RequestType::FeedUpdate, this);

    // First save the original system proxy settings
    m_systemHttpProxy = qgetenv("http_proxy");
    m_systemHttpsProxy = qgetenv("https_proxy");
    m_isSystemProxyDefined = (QNetworkProxy::applicationProxy().type() != QNetworkProxy::ProxyType::NoProxy);
    qCDebug(kastsFetcher) << "saved system proxy:" << m_systemHttpProxy << m_systemHttpsProxy << m_isSystemProxyDefined;

    // Set network proxy based on saved settings
    setNetworkProxy();

    // delay to allow the network access to settle before trying to access anything
    QTimer::singleShot(std::chrono::seconds(SettingsManager::self()->networkAccessDelay()), this, [this]() {
        // Refresh feeds on startup if allowed
        // NOTE: refresh+sync on startup is handled in Sync and not here, since it
        // requires credentials to be loaded before starting a refresh+sync
        // TODO: do we need error reporting if the conditions are not met?
        if (NetworkConnectionManager::instance().feedUpdatesAllowed()) {
            if (SettingsManager::self()->refreshOnStartup() && !(SettingsManager::self()->syncEnabled() && SettingsManager::self()->syncWhenUpdatingFeeds())) {
                fetchAll();
            }
        }

        // try(?) to resume downloads that were still running when the app was closed
        // connection checks will be done inside the method
        resumeDownloads();
    });

    // setup update timer if required
    initializeUpdateTimer();
    connect(SettingsManager::self(), &SettingsManager::autoFeedUpdateIntervalChanged, this, &Fetcher::initializeUpdateTimer);
    qCDebug(kastsObjects) << "Fetcher constructed" << this;
}

Fetcher::~Fetcher()
{
    qCDebug(kastsObjects) << "Fetcher destructed" << this;
}

void Fetcher::fetch(const QString &url)
{
    QStringList urls(url);
    fetch(urls);
}

void Fetcher::fetchAll()
{
    if (Sync::instance().syncEnabled() && SettingsManager::self()->syncWhenUpdatingFeeds()) {
        Sync::instance().doRegularSync(true);
    } else {
        QStringList urls;
        QSqlQuery query;
        query.prepare(QStringLiteral("SELECT url FROM Feeds WHERE archived=0;"));
        Database::instance().execute(query);
        while (query.next()) {
            urls += query.value(0).toString();
        }

        if (urls.count() > 0) {
            fetch(urls);
        }
    }
}

void Fetcher::fetch(const QStringList &urls)
{
    if (m_updating)
        return; // update is already running, do nothing

    m_updating = true;
    m_updateProgress = 0;
    m_updateTotal = urls.count();
    Q_EMIT updatingChanged(m_updating);
    Q_EMIT updateProgressChanged(m_updateProgress);
    Q_EMIT updateTotalChanged(m_updateTotal);

    qCDebug(kastsFetcher) << "Create fetchFeedsJob";
    FetchFeedsJob *fetchFeedsJob = new FetchFeedsJob(urls, this);
    connect(this, &Fetcher::cancelFetching, fetchFeedsJob, &FetchFeedsJob::abort);
    connect(fetchFeedsJob, &FetchFeedsJob::processedAmountChanged, this, [this](KJob *job, KJob::Unit unit, qulonglong amount) {
        qCDebug(kastsFetcher) << "FetchFeedsJob::processedAmountChanged:" << amount;
        Q_UNUSED(job);
        Q_ASSERT(unit == KJob::Unit::Items);
        m_updateProgress = amount;
        Q_EMIT updateProgressChanged(m_updateProgress);
    });
    connect(fetchFeedsJob, &FetchFeedsJob::result, this, [this, fetchFeedsJob]() {
        qCDebug(kastsFetcher) << "result slot of FetchFeedsJob";
        if (fetchFeedsJob->error() && !fetchFeedsJob->aborted()) {
            Q_EMIT error(ErrorLogModel::Type::FeedUpdate, fetchFeedsJob->errorString());
        }
        if (m_updating) {
            m_updating = false;
            Q_EMIT updatingChanged(m_updating);
        }
    });

    fetchFeedsJob->start();
    qCDebug(kastsFetcher) << "end of Fetcher::fetch";
}

void Fetcher::downloadEnclosure(const qint64 entryuid)
{
    QSqlQuery query;
    query.prepare(QStringLiteral(
        "SELECT * FROM Enclosures JOIN Entries ON Entries.entryuid=Enclosures.entryuid JOIN Feeds ON Feeds.feeduid=Enclosures.feeduid WHERE "
        "Enclosures.entryuid=:entryuid AND (Enclosures.type LIKE '%audio%' OR Enclosures.type LIKE '%video%') ORDER BY Enclosures.enclosureuid;"));
    query.bindValue(QStringLiteral(":entryuid"), entryuid);
    Database::instance().execute(query);
    while (query.next()) {
        DataTypes::EnclosureStatus status = DataTypes::dbToStatus(query.value(QStringLiteral("Enclosures.downloaded")).toInt());

        QString enclosureUrl = query.value(QStringLiteral("Enclosures.url")).toString();
        QString title = query.value(QStringLiteral("Entries.title")).toString();
        QString dirname = query.value(QStringLiteral("Feeds.dirname")).toString();
        qint64 size = query.value(QStringLiteral("Enclosures.size")).toInt();
        qint64 duration = query.value(QStringLiteral("Enclosures.duration")).toInt();
        QString path = StorageManager::enclosurePath(title, enclosureUrl, dirname);
        QString type = query.value(QStringLiteral("Enclosures.type")).toString();

        if (type.contains(QStringLiteral("audio")) || type.contains(QStringLiteral("video"))) {
            if (status == DataTypes::EnclosureStatus::Downloaded) {
                return;
            }

            enqueueEnclosureDownload(entryuid, enclosureUrl, path, title, size, duration);

            // stop after first enclosure that matches audio or video as type
            return;
        }
    }
}

void Fetcher::cancelEnclosureDownload(const qint64 entryuid)
{
    for (const QPointer<EnclosureDownloadJob> job : std::as_const(m_ongoingEnclosureDownloads)) {
        if (job->entryuid() == entryuid) {
            job->doKill();
        }
    }
    for (const QPointer<EnclosureDownloadJob> job : std::as_const(m_enclosureDownloadQueue)) {
        if (job->entryuid() == entryuid) {
            job->doKill();
        }
    }
}

void Fetcher::resumeDownloads()
{
    QList<qint64> entryuids;
    QSqlQuery query;
    query.prepare(QStringLiteral("SELECT entryuid FROM Enclosures WHERE downloaded=%1 OR downloaded=%2")
                      .arg(DataTypes::statusToDb(DataTypes::EnclosureStatus::Downloading))
                      .arg(DataTypes::EnclosureStatus::Queued));
    Database::instance().execute(query);
    while (query.next()) {
        qint64 entryuid = query.value(QStringLiteral("entryuid")).toLongLong();
        downloadEnclosure(entryuid);
    }
}

void Fetcher::enqueueEnclosureDownload(const qint64 entryuid,
                                       const QString &url,
                                       const QString &path,
                                       const QString &title,
                                       const qint64 size,
                                       const qint64 duration)
{
    QPointer<EnclosureDownloadJob> newDownloadJob = new EnclosureDownloadJob(entryuid, url, path, title, size, duration);

    connect(newDownloadJob, &KJob::processedAmountChanged, this, [this, entryuid](KJob *kjob, KJob::Unit unit, qulonglong amount) {
        Q_UNUSED(kjob)
        Q_ASSERT(unit == KJob::Unit::Bytes);

        qint64 downloadSize = static_cast<qint64>(amount);
        Q_EMIT enclosureDownloadProgress(entryuid, downloadSize);

        qCDebug(kastsFetcher) << "downloadSize for entryuid" << entryuid << ":" << downloadSize;
    });

    connect(newDownloadJob, &EnclosureDownloadJob::finished, this, [this, newDownloadJob]() {
        // This is called whenever a DownloadEnclosureJob has finished

        // First process potential errors
        if (newDownloadJob->error() != 0 && newDownloadJob->status() != EnclosureDownloadJob::Status::Canceled) {
            if (newDownloadJob->error() != QNetworkReply::OperationCanceledError) { // This should be superfluous wrt Status::Canceled
                Q_EMIT error(ErrorLogModel::Type::MediaDownload,
                             i18nc("@info:status %1 is the error message", "Error downloading media: %1", newDownloadJob->errorString()));
            }
        }

        // Update the queues
        if (m_ongoingEnclosureDownloads.contains(newDownloadJob)) {
            qCDebug(kastsFetcher) << "EnclosureDownloadJob removed from ongoingDownloads:" << newDownloadJob;
            m_ongoingEnclosureDownloads.remove(newDownloadJob);
        }
        if (m_enclosureDownloadQueue.contains(newDownloadJob)) {
            qCDebug(kastsFetcher) << "EnclosureDownloadJob removed from m_enclosureDownloadQueue:" << newDownloadJob;
            m_enclosureDownloadQueue.remove(m_enclosureDownloadQueue.indexOf(newDownloadJob));
        }

        processEnclosureDownloadQueue();
    });

    m_enclosureDownloadQueue.enqueue(newDownloadJob);
    processEnclosureDownloadQueue();
}

void Fetcher::processEnclosureDownloadQueue()
{
    while (m_ongoingEnclosureDownloads.count() < SettingsManager::self()->maximumParallelEpisodeDownloads() && !m_enclosureDownloadQueue.isEmpty()) {
        qCDebug(kastsFetcher) << "Current m_enclosureDownloadQueue.count()" << m_ongoingEnclosureDownloads.count();
        QPointer<EnclosureDownloadJob> newJob = m_enclosureDownloadQueue.dequeue();
        if (newJob && newJob->status() == EnclosureDownloadJob::Status::Queued) {
            qCDebug(kastsFetcher) << "Starting queued EnclosureDownloadJob" << newJob;
            m_ongoingEnclosureDownloads += newJob;
            newJob->start();
        }
    }
}

void Fetcher::getRedirectedUrl(const QUrl &url)
{
    QNetworkRequest request((QUrl(url)));
    NetworkAccessManager::setRequestType(request, NetworkAccessManager::RequestType::AudioStreaming);
    request.setTransferTimeout(5000); // wait 5 seconds; it will fall back to original url otherwise

    QNetworkReply *reply = m_manager->head(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        qCDebug(kastsFetcher) << "finished looking for redirect; this is the old url and the redirected url:" << url << reply->url();

        QUrl newUrl = reply->url();
        QTimer::singleShot(0, this, [this, url, newUrl]() {
            Q_EMIT foundRedirectedUrl(url, newUrl);
        });
        reply->deleteLater();
    });
}

QNetworkReply *Fetcher::get(QNetworkRequest &request) const
{
    return m_manager->get(request);
}

QNetworkReply *Fetcher::post(QNetworkRequest &request, const QByteArray &data) const
{
    return m_manager->post(request, data);
}

void Fetcher::initializeUpdateTimer()
{
    qCDebug(kastsFetcher) << "Fetcher::setUpdateTimer";
    qCDebug(kastsFetcher) << "new auto update interval =" << SettingsManager::self()->autoFeedUpdateInterval();

    if (m_updateTimer) {
        m_updateTimer->stop();
        m_updateTimer->disconnect();
        m_updateTimer->deleteLater();
        m_updateTimer = nullptr;
    }

    if (SettingsManager::self()->autoFeedUpdateInterval() > 0) {
        m_updateTriggerTime =
            QDateTime::currentDateTimeUtc().addSecs(3600 * SettingsManager::self()->autoFeedUpdateInterval()); // update interval specified in hours
        m_updateTimer = new QTimer(this);
        m_updateTimer->setTimerType(Qt::VeryCoarseTimer);

        connect(m_updateTimer, &QTimer::timeout, this, &Fetcher::checkUpdateTimer);

        m_updateTimer->start(m_checkInterval); // trigger every ten minutes
    }
}

void Fetcher::checkUpdateTimer()
{
    qCDebug(kastsFetcher) << "Fetcher::checkUpdateTimer; next automatic feed update in" << m_updateTriggerTime - QDateTime::currentDateTimeUtc();

    // add a few seconds as "fuzzy match" to avoid that the trigger is delayed
    // by another 10 minutes due to a difference of just a few milliseconds
    if (QDateTime::currentDateTimeUtc().addSecs(5) > m_updateTriggerTime) {
        qCDebug(kastsFetcher) << "Trigger for feed update has been reached; updating feeds now";
        QTimer::singleShot(0, this, &Fetcher::fetchAll);

        // set next update time
        m_updateTriggerTime =
            QDateTime::currentDateTimeUtc().addSecs(3600 * SettingsManager::self()->autoFeedUpdateInterval()); // update interval specified in hours
        qCDebug(kastsFetcher) << "new auto feed update trigger set to" << m_updateTriggerTime;
    }
}

void Fetcher::setNetworkProxy()
{
    SettingsManager *settings = SettingsManager::self();
    QNetworkProxy proxy;

    // define network proxy environment variable
    // this is needed for the audio backends which don't obey qt's settings
    QByteArray appProxy;
    if (!settings->proxyUser().isEmpty()) {
        appProxy += QUrl::toPercentEncoding(settings->proxyUser());
        if (!settings->proxyPassword().isEmpty()) {
            appProxy += ":" + QUrl::toPercentEncoding(settings->proxyPassword());
        }
        appProxy += "@";
    }
    appProxy += settings->proxyHost().toLocal8Bit() + ":" + QByteArray::number(settings->proxyPort());

    // type match to ProxyType from config.ksettings
    switch (settings->proxyType()) {
    case 1: // No Proxy
        proxy.setType(QNetworkProxy::NoProxy);
        QNetworkProxy::setApplicationProxy(proxy);

        // also reset environment variables if they have been set
        qunsetenv("http_proxy");
        qunsetenv("https_proxy");
        break;
    case 2: // HTTP
        proxy.setType(QNetworkProxy::HttpProxy);
        proxy.setHostName(settings->proxyHost());
        proxy.setPort(settings->proxyPort());
        proxy.setUser(settings->proxyUser());
        proxy.setPassword(settings->proxyPassword());
        QNetworkProxy::setApplicationProxy(proxy);

        // also set it through environment variables for the audio backends
        appProxy.prepend("http://");
        qputenv("http_proxy", appProxy);
        qputenv("https_proxy", appProxy);
        qCDebug(kastsFetcher) << "appProxy environment variable" << appProxy;
        break;
    case 3: // SOCKS 5
        proxy.setType(QNetworkProxy::Socks5Proxy);
        proxy.setHostName(settings->proxyHost());
        proxy.setPort(settings->proxyPort());
        proxy.setUser(settings->proxyUser());
        proxy.setPassword(settings->proxyPassword());
        QNetworkProxy::setApplicationProxy(proxy);

        // also set it through environment variables for the audio backends
        appProxy.prepend("socks5://");
        qputenv("http_proxy", appProxy);
        qputenv("https_proxy", appProxy);
        qCDebug(kastsFetcher) << "appProxy environment variable" << appProxy;
        break;
    case 0: // System Default
    default:
        QNetworkProxyFactory::setUseSystemConfiguration(true);

        // also reset env variables that might have been overridden
        if (!m_systemHttpProxy.isEmpty()) {
            qputenv("http_proxy", m_systemHttpProxy);
        } else {
            qunsetenv("http_proxy");
        }
        if (!m_systemHttpProxy.isEmpty()) {
            qputenv("https_proxy", m_systemHttpsProxy);
        } else {
            qunsetenv("https_proxy");
        }
        break;
    }

    qCDebug(kastsFetcher) << "Network proxy set to:" << QNetworkProxy::applicationProxy();
}

bool Fetcher::isSystemProxyDefined()
{
    return m_isSystemProxyDefined;
}
