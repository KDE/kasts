/**
 * SPDX-FileCopyrightText: 2017 (c) Matthieu Gallien <matthieu_gallien@yahoo.fr>
 * SPDX-FileCopyrightText: 2021-2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

#pragma once

#include <kmediasession/kmediasession.h>
#include <memory>

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QUrl>

#include <qtmetamacros.h>

#include "datatypes.h"
#include "errorlogmodel.h"

class AudioManagerPrivate;

class AudioManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(KMediaSession::MediaBackends currentBackend READ currentBackend WRITE setCurrentBackend NOTIFY currentBackendChanged)
    Q_PROPERTY(QList<KMediaSession::MediaBackends> availableBackends READ availableBackends CONSTANT)

    Q_PROPERTY(qint64 entryuid READ entryuid WRITE setEntryuid NOTIFY entryuidChanged)
    Q_PROPERTY(qint64 entryFeeduid READ entryFeeduid NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryTitle READ entryTitle NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryImage READ entryImage NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryContent READ entryContent NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryLink READ entryLink NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryAuthors READ entryAuthors NOTIFY entryDetailsChanged)
    Q_PROPERTY(QString entryFeedName READ entryFeedName NOTIFY entryDetailsChanged)

    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(KMediaSession::MediaStatus status READ status NOTIFY statusChanged)
    Q_PROPERTY(KMediaSession::PlaybackState playbackState READ playbackState NOTIFY playbackStateChanged)
    Q_PROPERTY(qreal playbackRate READ playbackRate WRITE setPlaybackRate NOTIFY playbackRateChanged)
    Q_PROPERTY(KMediaSession::Error error READ error NOTIFY errorChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(qint64 position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qint64 leftDuration READ leftDuration NOTIFY positionChanged)
    Q_PROPERTY(bool seekable READ seekable NOTIFY seekableChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY canPlayChanged)
    Q_PROPERTY(bool canSkipForward READ canSkipForward NOTIFY canSkipForwardChanged)
    Q_PROPERTY(bool canSkipBackward READ canSkipBackward NOTIFY canSkipBackwardChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY canGoNextChanged)
    Q_PROPERTY(bool isStreaming READ isStreaming NOTIFY isStreamingChanged)
    Q_PROPERTY(bool canSkipSilence READ canSkipSilence NOTIFY canSkipSilenceChanged)
    Q_PROPERTY(bool skipSilence READ skipSilence WRITE setSkipSilence NOTIFY skipSilenceChanged)

    Q_PROPERTY(qint64 sleepTime READ sleepTime WRITE setSleepTimer RESET stopSleepTimer NOTIFY sleepTimerChanged)
    Q_PROPERTY(qint64 remainingSleepTime READ remainingSleepTime NOTIFY remainingSleepTimeChanged)

public:
    static AudioManager &instance()
    {
        static AudioManager _instance;
        return _instance;
    }
    static AudioManager *create(QQmlEngine *engine, QJSEngine *)
    {
        engine->setObjectOwnership(&instance(), QQmlEngine::CppOwnership);
        return &instance();
    }

    ~AudioManager() override;

    [[nodiscard]] Q_INVOKABLE QString backendName(KMediaSession::MediaBackends backend) const;
    [[nodiscard]] KMediaSession::MediaBackends currentBackend() const;
    [[nodiscard]] QList<KMediaSession::MediaBackends> availableBackends() const;

    [[nodiscard]] qint64 entryuid() const;
    [[nodiscard]] qint64 entryFeeduid() const;
    [[nodiscard]] QString entryTitle() const;
    [[nodiscard]] QString entryImage() const;
    [[nodiscard]] QString entryContent() const;
    [[nodiscard]] QString entryLink() const;
    [[nodiscard]] QString entryAuthors() const;
    [[nodiscard]] QString entryFeedName() const;

    [[nodiscard]] bool muted() const;
    [[nodiscard]] qreal volume() const;
    [[nodiscard]] QUrl source() const;
    [[nodiscard]] KMediaSession::MediaStatus status() const;
    [[nodiscard]] KMediaSession::PlaybackState playbackState() const;
    [[nodiscard]] qreal playbackRate() const;
    [[nodiscard]] qreal minimumPlaybackRate() const;
    [[nodiscard]] qreal maximumPlaybackRate() const;
    [[nodiscard]] KMediaSession::Error error() const;
    [[nodiscard]] qint64 duration() const;
    [[nodiscard]] qint64 position() const;
    [[nodiscard]] qint64 leftDuration() const;
    [[nodiscard]] bool seekable() const;
    [[nodiscard]] bool canPlay() const;
    [[nodiscard]] bool canPause() const;
    [[nodiscard]] bool canSkipForward() const;
    [[nodiscard]] bool canSkipBackward() const;
    [[nodiscard]] bool canGoNext() const;
    [[nodiscard]] bool canSkipSilence() const;
    [[nodiscard]] bool skipSilence() const;

    qint64 sleepTime() const; // returns originally set sleep time
    qint64 remainingSleepTime() const; // returns remaining sleep time

    bool isStreaming() const;

Q_SIGNALS:
    void currentBackendChanged(KMediaSession::MediaBackends backend);

    void entryuidChanged(const qint64 entryuid);
    void entryDetailsChanged(const qint64 entryuid);

    void mutedChanged(const bool muted);
    void volumeChanged();
    void sourceChanged();
    void statusChanged(const KMediaSession::MediaStatus status);
    void playbackStateChanged(const KMediaSession::PlaybackState state);
    void playbackRateChanged(const qreal rate);
    void errorChanged(const KMediaSession::Error error);
    void durationChanged(const qint64 duration, const qint64 entryuid);
    void positionChanged(const qint64 position, const qint64 entryuid);
    void seekableChanged(const bool seekable);
    void canPlayChanged();
    void canPauseChanged();
    void canSkipForwardChanged();
    void canSkipBackwardChanged();
    void canGoNextChanged();
    void canSkipSilenceChanged();
    void skipSilenceChanged();

    void sleepTimerChanged(const qint64 duration);
    void remainingSleepTimeChanged(const qint64 duration);

    void isStreamingChanged();

    void logError(const ErrorLogModel::Type type, const QString &message);

    // mpris2 signals
    void raiseWindowRequested();
    void quitRequested();

public Q_SLOTS:
    void setCurrentBackend(const KMediaSession::MediaBackends backend);

    void setEntryuid(const qint64 entryuid);
    void setMuted(const bool muted);
    void setVolume(const qreal volume);
    void setPosition(const qint64 position);
    void setPlaybackRate(const qreal rate);
    void setSkipSilence(bool skip);
    void play();
    void pause();
    void playPause();
    void stop();
    void seek(const qint64 position);
    void skipBackward();
    void skipForward();
    void next();

    void setSleepTimer(const qint64 duration);
    void stopSleepTimer();

private Q_SLOTS:

    void mediaStatusChanged();
    void playerDurationChanged(const qint64 duration);
    void playerMutedChanged();
    void playerVolumeChanged();
    void savePlayPositionToDB(const qint64 position, const qint64 entryuid);
    void setEntryInfo(DataTypes::EntryFeedDetails entry);
    void prepareAudio(const QUrl &loadUrl);
    void checkForPendingOperations();
    void updateMetaData();

private:
    explicit AudioManager(QObject *parent = nullptr);

    friend class AudioManagerPrivate;

    std::unique_ptr<AudioManagerPrivate> d;
};
