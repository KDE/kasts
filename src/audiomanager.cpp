/**
 * SPDX-FileCopyrightText: 2017 (c) Matthieu Gallien <matthieu_gallien@yahoo.fr>
 * SPDX-FileCopyrightText: 2021-2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

#include "audiomanager.h"

#include <QEventLoop>
#include <QTimer>
#include <QtMath>
#include <algorithm>

#include <KLocalizedString>
#include <QLoggingCategory>

#include "audiologging.h"
#include "datamanager.h"
#include "fetcher.h"
#include "kastsstate.h"
#include "models/errorlogmodel.h"
#include "objectslogging.h"
#include "queuemodel.h"
#include "settingsmanager.h"
#include "statistics.h"
#include "storagemanager.h"
#include "utils/entryutils.h"
#include "utils/networkconnectionmanager.h"

#ifdef Q_OS_ANDROID
#include "android/androidplayer.h"
#endif

class AudioManagerPrivate
{
private:
    KMediaSession m_player = KMediaSession(QStringLiteral("kasts"),
                                           QStringLiteral("org.kde.kasts"),
                                           static_cast<KMediaSession::MediaBackends>(SettingsManager::self()->mediabackend()));

    qint64 m_entryuid = 0;
    DataTypes::EntryFeedDetails m_entry;
    bool m_readyToPlay = false;
    bool m_isSeekable = false;
    bool m_continuePlayback = false;

    // sort of lock mutex to prevent updating the player position while changing
    // sources (which will emit lots of playerPositionChanged signals)
    bool m_lockPositionSaving = false;

    // These are used to keep track of the last position that
    // positionSignificantlyChanged was emitted; the interval can be set here
    // the initial last position is set such that it will trigger on start or a
    // new track
    const qint64 m_significantInterval = 15000;
    qint64 m_lastSignificantPosition = -2 * m_significantInterval;

    // m_pendingSeek is used to indicate whether a seek action is still pending
    //   * -1 corresponds to no seek action pending
    //   * any positive value indicates that a seek to position=m_pendingSeek is
    //     still pending
    qint64 m_pendingSeek = -1;
    qreal m_pendingRate = -1.0;
    qreal m_pendingVolume = -1.0;

    QTimer *m_sleepTimer = nullptr;
    qint64 m_sleepTime = -1;
    qint64 m_remainingSleepTime = -1;

    bool m_isStreaming = false;
    bool m_tryingRedirectedUrl = false;

    friend class AudioManager;
};

AudioManager::AudioManager(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<AudioManagerPrivate>())
{
    d->m_player.setMpris2PauseInsteadOfStop(true);

    // restore state; also setting pending variables to make sure that the
    // correct value gets applied
    d->m_pendingRate = KastsState::self()->playbackRate() / 100.0;
    d->m_player.setPlaybackRate(KastsState::self()->playbackRate() / 100.0);

    d->m_pendingVolume = KastsState::self()->volume();
    d->m_player.setVolume(qRound(KastsState::self()->volume()));

    if (d->m_player.canSkipSilence()) {
        d->m_player.setSkipSilence(KastsState::self()->skipSilence());
    }

    // create object that will log playback statistics
    new Statistics(this);

#ifdef Q_OS_ANDROID
    // platform integration for Android
    new AndroidPlayer(this);
#endif

    connect(&d->m_player, &KMediaSession::currentBackendChanged, this, &AudioManager::currentBackendChanged);
    connect(&d->m_player, &KMediaSession::mutedChanged, this, &AudioManager::playerMutedChanged);
    connect(&d->m_player, &KMediaSession::volumeChanged, this, &AudioManager::playerVolumeChanged);
    connect(&d->m_player, &KMediaSession::sourceChanged, this, &AudioManager::sourceChanged);
    connect(&d->m_player, &KMediaSession::mediaStatusChanged, this, &AudioManager::statusChanged);
    connect(&d->m_player, &KMediaSession::mediaStatusChanged, this, &AudioManager::mediaStatusChanged);
    connect(&d->m_player, &KMediaSession::playbackStateChanged, this, &AudioManager::playbackStateChanged);
    connect(&d->m_player, &KMediaSession::playbackRateChanged, this, &AudioManager::playbackRateChanged);
    connect(&d->m_player, &KMediaSession::errorChanged, this, &AudioManager::errorChanged);
    connect(&d->m_player, &KMediaSession::durationChanged, this, &AudioManager::playerDurationChanged);
    connect(&d->m_player, &KMediaSession::positionChanged, this, [this](const qint64 position) {
        if (!d->m_lockPositionSaving && d->m_entryuid != 0) {
            Q_EMIT positionChanged(position, d->m_entryuid);
        }
    });
    connect(&d->m_player, &KMediaSession::canSkipSilenceChanged, this, &AudioManager::canSkipSilenceChanged);
    connect(&d->m_player, &KMediaSession::skipSilenceChanged, this, &AudioManager::skipSilenceChanged);

    // connect signals for MPRIS2
    connect(this, &AudioManager::canSkipForwardChanged, this, [this]() {
        d->m_player.setCanGoNext(canSkipForward());
    });
    connect(this, &AudioManager::canSkipBackwardChanged, this, [this]() {
        d->m_player.setCanGoPrevious(canSkipBackward());
    });
    connect(&d->m_player, &KMediaSession::nextRequested, this, &AudioManager::skipForward);
    connect(&d->m_player, &KMediaSession::previousRequested, this, &AudioManager::skipBackward);
    connect(&d->m_player, &KMediaSession::raiseWindowRequested, this, &AudioManager::raiseWindowRequested);
    connect(&d->m_player, &KMediaSession::quitRequested, this, &AudioManager::quitRequested);

    connect(&DataManager::instance(), &DataManager::entryQueueStatusChanged, this, &AudioManager::canGoNextChanged);
    // we'll send custom seekableChanged signal to work around possible backend glitches

    connect(this, &AudioManager::logError, &ErrorLogModel::instance(), &ErrorLogModel::monitorErrorMessages);
    connect(this, &AudioManager::positionChanged, this, &AudioManager::savePlayPositionToDB);
    connect(this, &AudioManager::entryuidChanged, this, &AudioManager::entryDetailsChanged);

    connect(&Fetcher::instance(), &Fetcher::entriesUpdated, this, [this](const QList<qint64> &entryuids) {
        if (entryuids.contains(d->m_entryuid)) {
            d->m_entry = DataManager::instance().getEntry(d->m_entryuid);
            Q_EMIT entryDetailsChanged(d->m_entryuid);
        }
    });

    // Encapsulated in singleShot to avoid a circular dependency of the Entry and AudioManager objects
    QTimer::singleShot(0, this, [this]() {
        // Check if an entry was playing when the program was shut down and restore it
        if (DataManager::instance().lastPlayingEntry() > 0) {
            setEntryuid(DataManager::instance().lastPlayingEntry());
        }

        // Also connect signal to make sure that the track is unloaded when
        // the enclosure disappears
        connect(&DataManager::instance(),
                &DataManager::enclosureStatusesChanged,
                this,
                [this](QList<DataTypes::EnclosureStatus> statuses, QList<qint64> entryuids) {
                    Q_ASSERT(statuses.size() == entryuids.size());
                    qsizetype index = entryuids.indexOf(d->m_entryuid);
                    if (index > -1 && index < statuses.size()) {
                        if (statuses[index] == DataTypes::EnclosureStatus::Downloadable) {
                            next();
                        } else if (statuses[index] == DataTypes::EnclosureStatus::Downloaded) {
                            // stop streaming and load the downloaded file instead
                            qint64 position = this->position();
                            setEntryuid(d->m_entryuid);
                            this->setPosition(position);
                        }
                    }
                });
    });

    qCDebug(kastsObjects) << "AudioManager constructed" << this;
}

AudioManager::~AudioManager()
{
    qCDebug(kastsObjects) << "AudioManager destructed" << this;
}

QString AudioManager::backendName(KMediaSession::MediaBackends backend) const
{
    qCDebug(kastsAudio) << "AudioManager::backendName()";
    return d->m_player.backendName(backend);
}

KMediaSession::MediaBackends AudioManager::currentBackend() const
{
    qCDebug(kastsAudio) << "AudioManager::currentBackend()";
    return d->m_player.currentBackend();
}

QList<KMediaSession::MediaBackends> AudioManager::availableBackends() const
{
    qCDebug(kastsAudio) << "AudioManager::availableBackends()";
    return d->m_player.availableBackends();
}

qint64 AudioManager::entryuid() const
{
    return d->m_entryuid;
}

qint64 AudioManager::entryFeeduid() const
{
    return d->m_entry.feeduid;
}

QString AudioManager::entryTitle() const
{
    return d->m_entry.title;
}

QString AudioManager::entryImage() const
{
    return EntryUtils::entryImage(d->m_entry.image,
                                  d->m_entry.feed.image,
                                  d->m_entry.enclosure.url,
                                  d->m_entry.enclosure.status,
                                  d->m_entry.title,
                                  d->m_entry.feed.dirname);
}

QString AudioManager::entryContent() const
{
    return d->m_entry.content;
}

QString AudioManager::entryLink() const
{
    return d->m_entry.link;
}

QString AudioManager::entryAuthors() const
{
    if (!d->m_entry.authors.isEmpty()) {
        return d->m_entry.authors;
    } else {
        return d->m_entry.feed.authors;
    }
}

QString AudioManager::entryFeedName() const
{
    return d->m_entry.feed.name;
}

bool AudioManager::muted() const
{
    return d->m_player.muted();
}

qreal AudioManager::volume() const
{
    // we fake the volume in case there is still a pending operation
    if (d->m_pendingVolume >= 0.0) {
        return d->m_pendingVolume;
    } else {
        return d->m_player.volume();
    }
}

QUrl AudioManager::source() const
{
    return d->m_player.source();
}

KMediaSession::Error AudioManager::error() const
{
    if (d->m_player.error() != KMediaSession::NoError) {
        qCDebug(kastsAudio) << "AudioManager::error" << d->m_player.error();
        // Some error occurred: probably best to unset the lastPlayingEntry to
        // avoid a deadlock when starting up again.
        DataManager::instance().setLastPlayingEntry(0);
    }

    return d->m_player.error();
}

qint64 AudioManager::duration() const
{
    // we fake the duration in case the track has not been properly loaded yet
    if (!d->m_readyToPlay) {
        if (d->m_entry.hasEnclosure) {
            return d->m_entry.enclosure.duration * 1000;
        } else {
            return 0;
        }
    } else if (d->m_player.duration() > 0) {
        return d->m_player.duration();
    } else if (d->m_entry.hasEnclosure) {
        return d->m_entry.enclosure.duration * 1000;
    } else {
        return 0;
    }
}

qint64 AudioManager::position() const
{
    // we fake the player position in case there is still a pending seek
    if (!d->m_readyToPlay) {
        if (d->m_entry.hasEnclosure) {
            return d->m_entry.playPosition;
        } else {
            return 0;
        }
    } else if (d->m_pendingSeek != -1) {
        return d->m_pendingSeek;
    } else {
        return d->m_player.position();
    }
}

bool AudioManager::seekable() const
{
    return d->m_isSeekable;
}

bool AudioManager::canPlay() const
{
    return (d->m_readyToPlay);
}

bool AudioManager::canPause() const
{
    return (d->m_readyToPlay);
}

bool AudioManager::canSkipForward() const
{
    return (d->m_readyToPlay);
}

bool AudioManager::canSkipBackward() const
{
    return (d->m_readyToPlay);
}

bool AudioManager::canSkipSilence() const
{
    return (d->m_player.canSkipSilence());
}

bool AudioManager::skipSilence() const
{
    return (d->m_player.skipSilence());
}

KMediaSession::PlaybackState AudioManager::playbackState() const
{
    return d->m_player.playbackState();
}

qreal AudioManager::playbackRate() const
{
    // we fake the player rate in case there is still a pending operation
    if (d->m_pendingRate > 0.0) {
        return d->m_pendingRate;
    } else {
        return d->m_player.playbackRate();
    }
}

qreal AudioManager::minimumPlaybackRate() const
{
    return d->m_player.minimumPlaybackRate();
}

qreal AudioManager::maximumPlaybackRate() const
{
    return d->m_player.maximumPlaybackRate();
}

bool AudioManager::isStreaming() const
{
    return d->m_isStreaming;
}

KMediaSession::MediaStatus AudioManager::status() const
{
    return d->m_player.mediaStatus();
}

void AudioManager::setCurrentBackend(const KMediaSession::MediaBackends backend)
{
    qCDebug(kastsAudio) << "AudioManager::setCurrentBackend(" << backend << ")";

    KMediaSession::PlaybackState currentState = playbackState();
    qint64 currentRate = playbackRate();
    qreal currentVolume = volume();

    if (!availableBackends().contains(backend)) {
        return;
    }

    d->m_player.setCurrentBackend(backend);

    setEntryuid(d->m_entryuid);
    if (currentState == KMediaSession::PlaybackState::PlayingState) {
        play();
    }

    // restoring the current playback rate and volume
    setPlaybackRate(currentRate);
    setVolume(currentVolume);

    SettingsManager::self()->setMediabackend(static_cast<int>(backend));
}
void AudioManager::setEntryuid(const qint64 entryuid)
{
    qCDebug(kastsAudio) << "begin AudioManager::setEntryuid" << entryuid;

    // First unset current track and save playing state, such that any signal
    // that still fires doesn't operate on the wrong track.

    // disconnect any pending redirectUrl signals
    bool signalDisconnect = disconnect(&Fetcher::instance(), &Fetcher::foundRedirectedUrl, this, nullptr);
    qCDebug(kastsAudio) << "disconnected dangling foundRedirectedUrl signal:" << signalDisconnect;

    // reset any pending seek action and lock position saving
    d->m_pendingSeek = -1;
    d->m_lockPositionSaving = true;
    d->m_lastSignificantPosition = -2 * d->m_significantInterval;

    DataTypes::EntryFeedDetails oldEntry = d->m_entry;
    d->m_entry = {};
    d->m_entryuid = 0;

    // Check if the previous track needs to be marked as read
    if (oldEntry.entryuid > 0) {
        if (!signalDisconnect) {
            qCDebug(kastsAudio) << "Checking previous track";
            qCDebug(kastsAudio) << "Left time" << (duration() - position());
            qCDebug(kastsAudio) << "MediaStatus" << d->m_player.mediaStatus();
            if (((duration() > 0) && (position() > 0) && ((duration() - position()) < SettingsManager::self()->markAsPlayedBeforeEnd() * 1000))
                || (d->m_player.mediaStatus() == KMediaSession::EndOfMedia)) {
                qCDebug(kastsAudio) << "Mark as read:" << oldEntry.title;
                DataManager::instance().setRead(true, QList<qint64>({oldEntry.entryuid}));
                stop();
                d->m_continuePlayback = SettingsManager::self()->continuePlayingNextEntry();
            } else {
                bool continuePlaying = d->m_continuePlayback; // saving to local bool because it will be overwritten by the stop action
                stop();
                d->m_continuePlayback = continuePlaying;
            }
        }
    }

    DataTypes::EntryFeedDetails entry = DataManager::instance().getEntry(entryuid);

    // do some checks on the new entry to see whether it's valid and not corrupted
    if (entry.hasEnclosure && entry.enclosure.enclosureuid > 0) {
        qCDebug(kastsAudio) << "Going to change source";
        setEntryInfo(entry);

        if (entry.enclosure.status == DataTypes::Downloaded) { // i.e. local file
            if (d->m_isStreaming) {
                d->m_isStreaming = false;
                Q_EMIT isStreamingChanged();
            }

            prepareAudio(QUrl::fromLocalFile(StorageManager::enclosurePath(entry.title, entry.enclosure.url, entry.feed.dirname)));
        } else {
            // i.e. streaming
            // we try the original url first; if this fails, we try again with
            // a url that has been resolved with respect to redirects
            if (!d->m_isStreaming) {
                d->m_isStreaming = true;
                Q_EMIT isStreamingChanged();
            }

            d->m_tryingRedirectedUrl = false;

            // if there is currently no track loaded (which usually happens
            // when the app has just been started up), then wait for the
            // networkAccessDelay before attempting to load the track
            std::chrono::duration waitPeriod = std::chrono::seconds(oldEntry.entryuid > 0 ? 0 : SettingsManager::self()->networkAccessDelay());

            QTimer::singleShot(waitPeriod, this, [this, entry]() {
                if (NetworkConnectionManager::instance().streamingAllowed()) {
                    prepareAudio(QUrl(entry.enclosure.url));
                } else {
                    setEntryuid(0);
                }
            });
        }

    } else {
        DataManager::instance().setLastPlayingEntry(0);
        d->m_entry = {};
        d->m_entryuid = 0;
        Q_EMIT entryuidChanged(0);
        d->m_player.stop();
        d->m_player.setSource(QUrl());
        d->m_readyToPlay = false;
        Q_EMIT durationChanged(0, 0);
        Q_EMIT positionChanged(0, 0);
        Q_EMIT canPlayChanged();
        Q_EMIT canPauseChanged();
        Q_EMIT canSkipForwardChanged();
        Q_EMIT canSkipBackwardChanged();
        Q_EMIT canGoNextChanged();
        d->m_isSeekable = false;
        Q_EMIT seekableChanged(false);
    }
}

void AudioManager::setMuted(const bool muted)
{
    d->m_player.setMuted(muted);
}

void AudioManager::setVolume(const qreal volume)
{
    qCDebug(kastsAudio) << "AudioManager::setVolume" << volume;

    d->m_player.setVolume(qRound(volume));

    if (d->m_pendingVolume >= 0.0 || !d->m_readyToPlay) {
        d->m_pendingVolume = volume;
        Q_EMIT volumeChanged();
    } else if (d->m_pendingVolume < 0.0 && d->m_readyToPlay) {
        d->m_player.setVolume(qRound(volume));
    }

    // Save state
    KastsState::self()->setVolume(volume);
    KastsState::self()->save();
}

void AudioManager::setPosition(const qint64 position)
{
    qCDebug(kastsAudio) << "AudioManager::setPosition" << position;

    seek(position);
}

void AudioManager::setPlaybackRate(const qreal rate)
{
    qCDebug(kastsAudio) << "AudioManager::setPlaybackRate" << rate;

    if (d->m_pendingRate > 0.0 || !d->m_readyToPlay) {
        d->m_pendingRate = rate;
        Q_EMIT playbackRateChanged(rate);
    } else if (d->m_pendingRate <= 0.0 && d->m_readyToPlay) {
        d->m_player.setPlaybackRate(rate);
    }

    // Save state
    KastsState::self()->setPlaybackRate(int(rate * 100));
    KastsState::self()->save();
}

void AudioManager::setSkipSilence(bool skip)
{
    qCDebug(kastsAudio) << "AudioManager::setSkipSilence" << skip;

    d->m_player.setSkipSilence(skip);

    // Save state
    KastsState::self()->setSkipSilence(skip);
    KastsState::self()->save();
}

void AudioManager::play()
{
    qCDebug(kastsAudio) << "AudioManager::play";

    // if we're streaming, check that we're still connected and check for metered
    // connection
    if (isStreaming()) {
        if (!NetworkConnectionManager::instance().streamingAllowed()) {
            if (NetworkConnectionManager::instance().networkReachable()) {
                qCDebug(kastsAudio) << "Refusing to play: streaming on metered connection not allowed";
                QString entryTitle;
                if (d->m_entry.entryuid > 0) {
                    entryTitle = d->m_entry.title;
                }
                Q_EMIT logError(ErrorLogModel::Type::MeteredStreamingNotAllowed,
                                i18nc("@info:status %1 is the episode title", "Streaming on metered connection not allowed for episode: %1", entryTitle));
                return;
            } else {
                qCDebug(kastsAudio) << "Refusing to play: no network connection";
                QString entryTitle;
                if (d->m_entry.entryuid > 0) {
                    entryTitle = d->m_entry.title;
                }
                Q_EMIT logError(ErrorLogModel::Type::NoNetwork,
                                i18nc("@info:status %1 is the episode title", "No network connection while attempting to stream episode: %1", entryTitle));
                return;
            }
        }
    }

    // setting m_continuePlayback will make sure that, if the audio stream is
    // still being prepared, that the playback will start once it's ready
    d->m_continuePlayback = true;

    if (d->m_readyToPlay) {
        d->m_player.play();
        d->m_isSeekable = true;
        Q_EMIT seekableChanged(d->m_isSeekable);

        if (d->m_entry.entryuid > 0 && d->m_entry.isNew) {
            DataManager::instance().setNew(false, QList<qint64>({d->m_entry.entryuid}));
        }
    }
}

void AudioManager::pause()
{
    qCDebug(kastsAudio) << "AudioManager::pause";

    // setting m_continuePlayback will make sure that, if the audio stream is
    // still being prepared, that the playback will pause once it's ready
    d->m_continuePlayback = false;

    if (d->m_readyToPlay) {
        d->m_isSeekable = true;
        d->m_player.pause();
    }
}

void AudioManager::playPause()
{
    if (playbackState() == KMediaSession::PlaybackState::PlayingState) {
        pause();
    } else {
        play();
    }
}

void AudioManager::stop()
{
    qCDebug(kastsAudio) << "AudioManager::stop";

    d->m_player.stop();
    d->m_continuePlayback = false;
    d->m_isSeekable = false;
    Q_EMIT seekableChanged(d->m_isSeekable);
}

void AudioManager::seek(const qint64 position)
{
    qCDebug(kastsAudio) << "AudioManager::seek" << position;

    // if there is still a pending seek, then we simply update that pending
    // value, and then manually send the positionChanged signal to have the UI
    // updated
    // NOTE: this can also happen while the streaming URL is still resolving, so
    // we also allow seeking even when the track is not yet readyToPlay.
    if (d->m_pendingSeek != -1 || !d->m_readyToPlay) {
        d->m_pendingSeek = position;
        Q_EMIT positionChanged(position, d->m_entryuid);
    } else if (d->m_pendingSeek == -1 && d->m_readyToPlay) {
        d->m_player.setPosition(position);
    }
}

void AudioManager::skipForward()
{
    qCDebug(kastsAudio) << "AudioManager::skipForward";
    seek(std::min((position() + (1000 * SettingsManager::skipForward())), duration()));
}

void AudioManager::skipBackward()
{
    qCDebug(kastsAudio) << "AudioManager::skipBackward";
    seek(std::max((qint64)0, (position() - (1000 * SettingsManager::skipBackward()))));
}

bool AudioManager::canGoNext() const
{
    if (d->m_entry.entryuid > 0) {
        int index = QueueModel::instance().queue().indexOf(d->m_entryuid);
        if (index >= 0) {
            // check if there is a next track
            if (index < QueueModel::instance().queue().count() - 1) {
                // TODO: use QueueModel::instance().data() here???
                DataTypes::EntryFeedDetails next_entry = DataManager::instance().getEntry(QueueModel::instance().queue()[index + 1]);
                if (next_entry.entryuid > 0 && next_entry.hasEnclosure) {
                    qCDebug(kastsAudio) << "Enclosure status of next track" << next_entry.title << next_entry.enclosure.status;
                    if (next_entry.enclosure.status == DataTypes::Downloaded) {
                        return true;
                    } else {
                        if (NetworkConnectionManager::instance().streamingAllowed()) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

void AudioManager::next()
{
    if (canGoNext()) {
        int index = QueueModel::instance().queue().indexOf(d->m_entryuid);
        qCDebug(kastsAudio) << "Skipping to" << QueueModel::instance().queue()[index + 1];
        setEntryuid(QueueModel::instance().queue()[index + 1]);
    } else {
        qCDebug(kastsAudio) << "Next track cannot be played, changing entryuid to 0";
        setEntryuid(0);
    }
}

void AudioManager::mediaStatusChanged()
{
    qCDebug(kastsAudio) << "AudioManager::mediaStatusChanged" << d->m_player.mediaStatus();

    // File has reached the end and has stopped
    if (d->m_player.mediaStatus() == KMediaSession::EndOfMedia) {
        next();
    }

    // if there is a problem with the current track, make sure that it's not
    // loaded again when the application is restarted, skip to next track and
    // delete the enclosure
    if (d->m_player.mediaStatus() == KMediaSession::InvalidMedia) {
        // if we're streaming and we haven't tried already, we try one more time
        // with the url after resolving all redirects
        if (d->m_isStreaming && !d->m_tryingRedirectedUrl) {
            // call method which will try to make sure that the stream will skip
            // to the previously save position and make sure that the duration
            // and position are reported correctly
            // i.e. streaming; we first want to resolve the real URL, following
            // redirects
            d->m_tryingRedirectedUrl = true;
            QUrl loadUrl = QUrl(d->m_entry.enclosure.url);
            Fetcher::instance().getRedirectedUrl(loadUrl);
            connect(&Fetcher::instance(), &Fetcher::foundRedirectedUrl, this, [this, loadUrl](const QUrl &oldUrl, const QUrl &newUrl) {
                qCDebug(kastsAudio) << oldUrl << newUrl;
                if (loadUrl == oldUrl) {
                    bool signalDisconnect = disconnect(&Fetcher::instance(), &Fetcher::foundRedirectedUrl, this, nullptr);
                    qCDebug(kastsAudio) << "disconnected" << signalDisconnect;

                    // call method which will try to make sure that the stream will skip
                    // to the previously save position and make sure that the duration
                    // and position are reported correctly
                    prepareAudio(newUrl);
                }
            });
        } else { // not streaming or already tried the redirected url
            // delete the enclosure after the track has been unloaded
            Q_EMIT logError(ErrorLogModel::Type::InvalidMedia,
                            i18nc("@info:status %1 is the episode title", "Invalid Media for episode: %1", d->m_entry.title));
            qint64 badEntryuid = d->m_entryuid;
            DataManager::instance().setLastPlayingEntry(0);
            stop();
            next();
            DataManager::instance().deleteEnclosures(QList<qint64>({badEntryuid}));
        }
    }
}

void AudioManager::playerDurationChanged(const qint64 duration)
{
    qCDebug(kastsAudio) << "AudioManager::playerDurationChanged" << duration;

    // Check if duration mentioned in enclosure corresponds to real duration
    if (d->m_entry.hasEnclosure) {
        if (duration > 0 && (duration / 1000) != d->m_entry.enclosure.duration) {
            qCDebug(kastsAudio) << "Correcting duration of" << d->m_entry.title << "to" << duration / 1000 << "(was" << d->m_entry.enclosure.duration << ")";
            DataManager::instance().setEnclosureDurations(QList<qint64>({duration / 1000}), QList<qint64>({d->m_entryuid}));
            // also update duration on locally stored value
            d->m_entry.enclosure.duration = duration / 1000;
        }
    }

    qint64 correctedDuration = duration;
    QTimer::singleShot(0, this, [this, correctedDuration]() {
        Q_EMIT durationChanged(correctedDuration, d->m_entryuid);
    });
}

void AudioManager::playerVolumeChanged()
{
    qCDebug(kastsAudio) << "AudioManager::playerVolumeChanged" << d->m_player.volume();

    QTimer::singleShot(0, this, [this]() {
        Q_EMIT volumeChanged();
    });
}

void AudioManager::playerMutedChanged()
{
    qCDebug(kastsAudio) << "AudioManager::playerMutedChanged" << muted();

    QTimer::singleShot(0, this, [this]() {
        Q_EMIT mutedChanged(muted());
    });
}

void AudioManager::savePlayPositionToDB(const qint64 position, const qint64 entryuid)

{
    qCDebug(kastsAudio) << "AudioManager::savePlayPositionToDB";

    // First check if there are still pending operations
    checkForPendingOperations();

    if (!d->m_lockPositionSaving && entryuid != 0) {
        if (abs(position - d->m_lastSignificantPosition) > d->m_significantInterval || position == 0) {
            qCDebug(kastsAudio) << "Play position changed significantly" << position;
            d->m_lastSignificantPosition = position;

            // Also make sure to save the current play position to the database
            // and the locally stored value in m_entry
            DataManager::instance().setPlayPositions(QList<qint64>({position}), QList<qint64>({entryuid}));
            d->m_entry.playPosition = position;
        }
    }
}

void AudioManager::setEntryInfo(DataTypes::EntryFeedDetails entry)
{
    // Set info for next track in preparation for the actual audio player to be
    // set up and configured.  We set all the info based on what's in the entry
    // and disable all the controls until the track is ready to be played

    d->m_player.setSource(QUrl());
    d->m_entry = entry;
    d->m_entryuid = entry.entryuid;
    Q_EMIT entryuidChanged(d->m_entryuid);

    qint64 newDuration = entry.enclosure.duration * 1000;
    qint64 newPosition = entry.playPosition;
    if (newPosition > newDuration && newPosition < 0) {
        newPosition = 0;
    }

    // Emit positionChanged and durationChanged signals to make sure that
    // the GUI can see the faked values (if needed)
    Q_EMIT durationChanged(newDuration, d->m_entryuid);
    Q_EMIT positionChanged(newPosition, d->m_entryuid);

    d->m_readyToPlay = false;
    Q_EMIT canPlayChanged();
    Q_EMIT canPauseChanged();
    Q_EMIT canSkipForwardChanged();
    Q_EMIT canSkipBackwardChanged();
    Q_EMIT canGoNextChanged();
    d->m_isSeekable = false;
    Q_EMIT seekableChanged(false);
}

void AudioManager::prepareAudio(const QUrl &loadUrl)
{
    d->m_player.setSource(loadUrl);

    // save the current playing track in the settingsfile for restoring on startup
    DataManager::instance().setLastPlayingEntry(d->m_entryuid);
    qCDebug(kastsAudio) << "Changed source to" << d->m_entry.title;

    d->m_player.pause();

    qint64 newDuration = duration();

    qint64 startingPosition = d->m_entry.playPosition;
    qCDebug(kastsAudio) << "Changing position to" << startingPosition / 1000 << "sec";
    // if a seek is still pending then we don't set the position here
    // this can happen e.g. if a chapter marker was clicked on a non-playing entry
    if (d->m_pendingSeek == -1) {
        if (startingPosition <= newDuration) {
            d->m_pendingSeek = startingPosition;
        } else {
            d->m_pendingSeek = -1;
        }
    }

    // Emit positionChanged and durationChanged signals to make sure that
    // the GUI can see the faked values (if needed)
    qint64 newPosition = position();
    Q_EMIT durationChanged(newDuration, d->m_entryuid);
    Q_EMIT positionChanged(newPosition, d->m_entryuid);

    d->m_readyToPlay = true;
    Q_EMIT canPlayChanged();
    Q_EMIT canPauseChanged();
    Q_EMIT canSkipForwardChanged();
    Q_EMIT canSkipBackwardChanged();
    Q_EMIT canGoNextChanged();
    d->m_isSeekable = true;
    Q_EMIT seekableChanged(true);

    qCDebug(kastsAudio) << "Duration reported by d->m_player" << d->m_player.duration();
    qCDebug(kastsAudio) << "Duration reported by enclosure (in ms)" << d->m_entry.enclosure.duration * 1000;
    qCDebug(kastsAudio) << "Duration reported by AudioManager" << newDuration;
    qCDebug(kastsAudio) << "Position reported by d->m_player" << d->m_player.position();
    qCDebug(kastsAudio) << "Saved position stored in enclosure (in ms)" << startingPosition;
    qCDebug(kastsAudio) << "Position reported by AudioManager" << newPosition;

    if (d->m_continuePlayback) {
        // we call play() and not d->m_player.play() because we want to trigger
        // things like inhibit suspend
        play();
    } else {
        pause();
    }

    d->m_lockPositionSaving = false;

    // set metadata for MPRIS2
    updateMetaData();
}

void AudioManager::checkForPendingOperations()
{
    qint64 position = d->m_player.position();
    qCDebug(kastsAudio) << "Seek pending?" << d->m_pendingSeek;
    qCDebug(kastsAudio) << "Current position" << position;

    // FIXME: the LoadedMedia+PlayingState test is a workaround for a broken
    // qtmultimedia backend; LoadedMedia should never be allowed in the
    // PlayingState according to docs.  Remove this when upstream is fixed.

    // Check if we're supposed to skip to a new position
    if ((d->m_player.mediaStatus() == KMediaSession::BufferedMedia
         || (d->m_player.mediaStatus() == KMediaSession::LoadedMedia && d->m_player.playbackState() == KMediaSession::PlayingState))
        && d->m_player.duration() > 0) {
        // check for pending position changes
        if (d->m_pendingSeek != -1) {
            if (abs(d->m_pendingSeek - position) > 2000) {
                qCDebug(kastsAudio) << "Position seek still pending to position" << d->m_pendingSeek;
                qCDebug(kastsAudio) << "Current reported position and duration" << d->m_player.position() << d->m_player.duration();
                // be very careful because this setPosition call will trigger
                // a positionChanged signal, which will be nested, so we call it in
                // a QTimer::singleShot
                if (playbackState() == KMediaSession::PlaybackState::PlayingState) {
                    qint64 seekPosition = d->m_pendingSeek;
                    QTimer::singleShot(0, this, [this, seekPosition]() {
                        d->m_player.setPosition(seekPosition);
                    });
                }
            } else {
                qCDebug(kastsAudio) << "Pending position seek has been executed; to position" << d->m_pendingSeek;
                d->m_pendingSeek = -1;
            }
        }

        // check for pending rate changes
        if (d->m_pendingRate > 0.0 && playbackState() == KMediaSession::PlaybackState::PlayingState) {
            if (d->m_pendingRate != d->m_player.playbackRate()) {
                qCDebug(kastsAudio) << "Playback rate still pending to" << d->m_pendingRate;
                qreal rate = d->m_pendingRate;
                // using QTimer::singleShot to avoid loop
                QTimer::singleShot(0, this, [this, rate]() {
                    d->m_player.setPlaybackRate(rate);
                });
            } else {
                qCDebug(kastsAudio) << "Pending playback rate has been executed; to" << d->m_pendingRate;
                d->m_pendingRate = -1.0;
            }
        }

        // check for pending volume changes
        if (d->m_pendingVolume > 0.0 && playbackState() == KMediaSession::PlaybackState::PlayingState) {
            if (d->m_pendingVolume != d->m_player.volume()) {
                qCDebug(kastsAudio) << "Volume change still pending to" << d->m_pendingVolume;
                qreal volume = d->m_pendingVolume;
                // using QTimer::singleShot to avoid loop
                QTimer::singleShot(0, this, [this, volume]() {
                    d->m_player.setVolume(volume);
                });
            } else {
                qCDebug(kastsAudio) << "Pending volume change has been executed; to" << d->m_pendingVolume;
                d->m_pendingVolume = -1.0;
            }
        }
    }
}

void AudioManager::updateMetaData()
{
    // set metadata for MPRIS2
    if (!d->m_entry.title.isEmpty()) {
        d->m_player.metaData()->setTitle(d->m_entry.title);
    }
    // TODO: set URL?? StorageManager::enclosurePath(entry.title, entry.enclosure.url, entry.feed.dirname);
    if (!d->m_entry.feed.name.isEmpty()) {
        d->m_player.metaData()->setAlbum(d->m_entry.feed.name);
    }
    if (!d->m_entry.authors.isEmpty()) {
        d->m_player.metaData()->setArtist(d->m_entry.authors);
    }
    if (!d->m_entry.image.isEmpty()) {
        d->m_player.metaData()->setArtworkUrl(QUrl(EntryUtils::entryImage(d->m_entry.image,
                                                                          d->m_entry.feed.image,
                                                                          d->m_entry.enclosure.url,
                                                                          d->m_entry.enclosure.status,
                                                                          d->m_entry.title,
                                                                          d->m_entry.feed.dirname)));
    }
}

qint64 AudioManager::leftDuration() const
{
    qreal rate = 1.0;
    if (SettingsManager::self()->adjustTimeLeft()) {
        rate = playbackRate();
        rate = (rate > 0.0) ? rate : 1.0;
    }
    qint64 diff = duration() - position();
    return (diff / rate);
}

qint64 AudioManager::sleepTime() const
{
    if (d->m_sleepTimer) {
        return d->m_sleepTime;
    } else {
        return -1;
    }
}

qint64 AudioManager::remainingSleepTime() const
{
    if (d->m_sleepTimer) {
        return d->m_remainingSleepTime;
    } else {
        return -1;
    }
}

void AudioManager::setSleepTimer(const qint64 duration)
{
    if (duration > 0) {
        if (d->m_sleepTimer) {
            stopSleepTimer();
        }

        d->m_sleepTime = duration;
        d->m_remainingSleepTime = duration;

        d->m_sleepTimer = new QTimer(this);
        connect(d->m_sleepTimer, &QTimer::timeout, this, [this]() {
            (d->m_remainingSleepTime)--;
            if (d->m_remainingSleepTime > 0) {
                Q_EMIT remainingSleepTimeChanged(remainingSleepTime());
            } else {
                pause();
                stopSleepTimer();
            }
        });
        d->m_sleepTimer->start(1000);

        Q_EMIT sleepTimerChanged(duration);
        Q_EMIT remainingSleepTimeChanged(remainingSleepTime());
    } else {
        stopSleepTimer();
    }
}

void AudioManager::stopSleepTimer()
{
    if (d->m_sleepTimer) {
        d->m_sleepTime = -1;
        d->m_remainingSleepTime = -1;

        delete d->m_sleepTimer;
        d->m_sleepTimer = nullptr;

        Q_EMIT sleepTimerChanged(-1);
        Q_EMIT remainingSleepTimeChanged(-1);
    }
}
