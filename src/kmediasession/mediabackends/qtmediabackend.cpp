/**
 * SPDX-FileCopyrightText: 2022-2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

#include "qtmediabackend.h"
#include "qtmediabackendlogging.h"

#include <memory>

#include <QAudio>
#include <QAudioBufferOutput>
#include <QAudioDevice>
#include <QAudioOutput>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMediaDevices>
#include <QMediaMetaData>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

class QtMediaBackendPrivate
{
private:
    friend class QtMediaBackend;

    KMediaSession *m_KMediaSession = nullptr;

    QMediaPlayer m_player;
    QAudioOutput m_output;

    QMediaDevices m_mediaDevices;

    std::unique_ptr<QTemporaryDir> imageCacheDir = nullptr;

    KMediaSession::Error translateErrorEnum(QMediaPlayer::Error errorEnum);
    KMediaSession::MediaStatus translateMediaStatusEnum(QMediaPlayer::MediaStatus mediaEnum);
    KMediaSession::PlaybackState translatePlaybackStateEnum(QMediaPlayer::PlaybackState playbackStateEnum);

    void parseMetaData();

    // stuff related to silence skipping
    bool m_skipSilence = false;
    QAudioBufferOutput *m_bufferOutput = nullptr;
    QElapsedTimer m_silenceTimer;
    bool m_inSilence = false;
    bool m_isSkippingSilence = false;

    const double m_silenceThresholdDb = -35.0;
    const qint64 m_minSilenceDurationMs = 200;
    const qreal m_skipRate = 10;
    qreal m_normalRate = 1.0;
};

QtMediaBackend::QtMediaBackend(QObject *parent)
    : AbstractMediaBackend(parent)
    , d(std::make_unique<QtMediaBackendPrivate>())
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::QtMediaBackend";

    d->m_KMediaSession = static_cast<KMediaSession *>(parent);

    d->m_player.setAudioOutput(&d->m_output);

    // connect to QMediaPlayer signals and dispatch to AbstractMediaBackend
    // signals and add debug output
    connect(&d->m_output, &QAudioOutput::mutedChanged, this, &QtMediaBackend::playerMutedSignalChanges);
    connect(&d->m_output, &QAudioOutput::volumeChanged, this, &QtMediaBackend::playerVolumeSignalChanges);
    connect(&d->m_player, &QMediaPlayer::sourceChanged, this, &QtMediaBackend::playerSourceSignalChanges);
    connect(&d->m_player, &QMediaPlayer::playbackStateChanged, this, &QtMediaBackend::playerStateSignalChanges);
    connect(&d->m_player, QOverload<QMediaPlayer::Error, const QString &>::of(&QMediaPlayer::errorOccurred), this, &QtMediaBackend::playerErrorSignalChanges);
    connect(&d->m_player, &QMediaPlayer::metaDataChanged, this, &QtMediaBackend::playerMetaDataSignalChanges);
    connect(&d->m_player, &QMediaPlayer::mediaStatusChanged, this, &QtMediaBackend::mediaStatusSignalChanges);
    connect(&d->m_player, &QMediaPlayer::playbackRateChanged, this, &QtMediaBackend::playerPlaybackRateSignalChanges);
    connect(&d->m_player, &QMediaPlayer::durationChanged, this, &QtMediaBackend::playerDurationSignalChanges);
    connect(&d->m_player, &QMediaPlayer::positionChanged, this, &QtMediaBackend::playerPositionSignalChanges);
    connect(&d->m_player, &QMediaPlayer::seekableChanged, this, &QtMediaBackend::playerSeekableSignalChanges);

    // Signal is emitted whenever the global output device is changed and we must manually move ourselves to that device.
    connect(&d->m_mediaDevices, &QMediaDevices::audioOutputsChanged, this, [this] {
        qCDebug(QtMediaBackendLog) << "Audio output device changed";
        d->m_output.setDevice(QAudioDevice{});
    });
}

QtMediaBackend::~QtMediaBackend()
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::~QtMediaBackend";
    d->m_player.stop();
}

KMediaSession::MediaBackends QtMediaBackend::backend() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::backend()";
    return KMediaSession::MediaBackends::Qt;
}

bool QtMediaBackend::muted() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::muted()";
    return d->m_output.isMuted();
}

qreal QtMediaBackend::volume() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::volume()";
    qreal realVolume = static_cast<qreal>(d->m_output.volume());
    qreal userVolume = static_cast<qreal>(QAudio::convertVolume(realVolume, QAudio::LinearVolumeScale, QAudio::LogarithmicVolumeScale));

    return userVolume * 100.0;
}

QUrl QtMediaBackend::source() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::source()";
    return d->m_player.source();
}

KMediaSession::MediaStatus QtMediaBackend::mediaStatus() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::mediaStatus()";
    return d->translateMediaStatusEnum(d->m_player.mediaStatus());
}

KMediaSession::PlaybackState QtMediaBackend::playbackState() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::playbackState()";
    return d->translatePlaybackStateEnum(d->m_player.playbackState());
}

qreal QtMediaBackend::playbackRate() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::playbackRate()";
    if (d->m_isSkippingSilence) {
        return d->m_normalRate;
    } else {
        return d->m_player.playbackRate();
    }
}

KMediaSession::Error QtMediaBackend::error() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::error()";
    return d->translateErrorEnum(d->m_player.error());
}

qint64 QtMediaBackend::duration() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::duration()";
    return d->m_player.duration();
}

qint64 QtMediaBackend::position() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::position()";
    return d->m_player.position();
}

bool QtMediaBackend::seekable() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::seekable()";
    return d->m_player.isSeekable();
}

bool QtMediaBackend::canSkipSilence() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::canSkipSilence()";
    // HACK: skip silence only works with the ffmpeg backend, but there
    // currently is no API to check the backend, so we use a "proxy" flag, even
    // though these don't fully overlap.
    return d->m_player.pitchCompensationAvailability() != QMediaPlayer::PitchCompensationAvailability::Unavailable;
}

bool QtMediaBackend::skipSilence() const
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::skipSilence()";
    return d->m_skipSilence;
}

void QtMediaBackend::setMuted(bool muted)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setMuted(" << muted << ")";
    d->m_output.setMuted(muted);
}

void QtMediaBackend::setVolume(qreal volume)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setVolume(" << volume << ")";

    qreal realVolume = static_cast<qreal>(QAudio::convertVolume(volume / 100.0, QAudio::LogarithmicVolumeScale, QAudio::LinearVolumeScale));
    d->m_output.setVolume(realVolume);
}

void QtMediaBackend::setSource(const QUrl &source)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setSource(" << source << ")";
    d->m_player.setSource(source);
}

void QtMediaBackend::setPosition(qint64 position)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setPosition(" << position << ")";
    d->m_player.setPosition(position);
}

void QtMediaBackend::setPlaybackRate(qreal rate)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setPlaybackRate(" << rate << ")";
    if (d->m_isSkippingSilence) {
        d->m_normalRate = rate;
        Q_EMIT playbackRateChanged(rate);
    } else {
        d->m_player.setPlaybackRate(rate);
    }
}

void QtMediaBackend::setSkipSilence(bool skip)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::setSkipSilence(" << skip << ")";
    if (d->m_skipSilence != skip) {
        if (skip) {
            // set up and connect output buffer used for silence skipping
            QAudioFormat format;
            format.setSampleRate(44100);
            format.setChannelCount(1);
            format.setSampleFormat(QAudioFormat::Int16);

            d->m_bufferOutput = new QAudioBufferOutput(format, this);
            d->m_player.setAudioBufferOutput(d->m_bufferOutput);

            connect(d->m_bufferOutput, &QAudioBufferOutput::audioBufferReceived, this, &QtMediaBackend::checkSilence);
        } else {
            // make sure to align this with checkSilence when silence ends
            // reset everything
            d->m_inSilence = false;
            if (d->m_isSkippingSilence) {
                qCDebug(QtMediaBackendLog) << "QtMediaBackend::checkSilence: stop skipping silence";
                d->m_silenceTimer.invalidate();
                d->m_player.setPlaybackRate(d->m_normalRate);
                // we only reset m_isSkippingSilence now to avoid the rate changed signal to be emitted
                d->m_isSkippingSilence = false;
            }

            // this should also disconnect the signal
            delete d->m_bufferOutput;
        }

        d->m_skipSilence = skip;
        QTimer::singleShot(0, this, [this, skip]() {
            Q_EMIT skipSilenceChanged(skip);
        });
    }
}

void QtMediaBackend::pause()
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::pause()";
    d->m_player.pause();
}

void QtMediaBackend::play()
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::play()";
    d->m_player.play();
}

void QtMediaBackend::stop()
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackend::stop()";
    d->m_player.stop();
}

void QtMediaBackend::playerMutedSignalChanges(bool muted)
{
    QTimer::singleShot(0, this, [this, muted]() {
        qCDebug(QtMediaBackendLog) << "QtMediaBackend::mutedChanged(" << muted << ")";
        Q_EMIT mutedChanged(muted);
    });
}

void QtMediaBackend::playerVolumeSignalChanges(float volume)
{
    qreal realVolume = static_cast<qreal>(volume);
    qreal userVolume = static_cast<qreal>(QAudio::convertVolume(realVolume, QAudio::LinearVolumeScale, QAudio::LogarithmicVolumeScale)) * 100.0;
    QTimer::singleShot(0, this, [this, userVolume]() {
        qCDebug(QtMediaBackendLog) << "QtMediaBackend::volumeChanged(" << userVolume << ")";
        Q_EMIT volumeChanged(userVolume);
    });
}

void QtMediaBackend::playerSourceSignalChanges(const QUrl &media)
{
    QUrl source = media;

    QTimer::singleShot(0, this, [this, source]() {
        qCDebug(QtMediaBackendLog) << "QtMediaBackend::sourceChanged(" << source << ")";
        Q_EMIT sourceChanged(source);
    });
}

void QtMediaBackend::mediaStatusSignalChanges(const QMediaPlayer::MediaStatus &qtMediaStatus)
{
    const KMediaSession::MediaStatus mediaStatus = d->translateMediaStatusEnum(qtMediaStatus);
    QTimer::singleShot(0, this, [this, mediaStatus]() {
        Q_EMIT mediaStatusChanged(mediaStatus);
    });
}

void QtMediaBackend::playerStateSignalChanges(const QMediaPlayer::PlaybackState &qtPlaybackState)
{
    const KMediaSession::PlaybackState playbackState = d->translatePlaybackStateEnum(qtPlaybackState);
    QTimer::singleShot(0, this, [this, playbackState]() {
        Q_EMIT playbackStateChanged(playbackState);
    });
}

void QtMediaBackend::playerPlaybackRateSignalChanges(const qreal &playbackRate)
{
    // only emit if we're not skipping silence
    if (!d->m_isSkippingSilence) {
        QTimer::singleShot(0, this, [this, playbackRate]() {
            Q_EMIT playbackRateChanged(playbackRate);
        });
    }
}

void QtMediaBackend::playerErrorSignalChanges(const QMediaPlayer::Error &error)
{
    QTimer::singleShot(0, this, [this, error]() {
        Q_EMIT errorChanged(d->translateErrorEnum(error));
    });
}

void QtMediaBackend::playerDurationSignalChanges(qint64 newDuration)
{
    QTimer::singleShot(0, this, [this, newDuration]() {
        qCDebug(QtMediaBackendLog) << "QtMediaBackend::durationChanged(" << newDuration << ")";
        Q_EMIT durationChanged(newDuration);
    });
}

void QtMediaBackend::playerPositionSignalChanges(qint64 newPosition)
{
    QTimer::singleShot(0, this, [this, newPosition]() {
        qCDebug(QtMediaBackendLog) << "QtMediaBackend::positionChanged(" << newPosition << ")";
        Q_EMIT positionChanged(newPosition);
    });
}

void QtMediaBackend::playerSeekableSignalChanges(bool seekable)
{
    QTimer::singleShot(0, this, [this, seekable]() {
        Q_EMIT seekableChanged(seekable);
    });
}

void QtMediaBackend::playerMetaDataSignalChanges()
{
    d->parseMetaData();
}

void QtMediaBackend::checkSilence(const QAudioBuffer &buffer)
{
    if (!buffer.isValid() || buffer.frameCount() == 0) {
        return;
    }

    qCDebug(QtMediaBackendLog) << "QtMediaBackend::checkSilence()";

    // RMS value of 16-bit PCM samples
    const qint16 *data = buffer.constData<qint16>();
    const int sampleCount = buffer.sampleCount();
    double sumSquares = 0.0;

    for (int i = 0; i < sampleCount; i++) {
        double normalized = data[i] / 32768.0;
        sumSquares += normalized * normalized;
    }

    double rms = qSqrt(sumSquares / sampleCount);
    double db = (rms > 0.0) ? 20.0 * std::log10(rms) : -100.0;

    if (db < d->m_silenceThresholdDb) {
        if (!d->m_inSilence) {
            qCDebug(QtMediaBackendLog) << "QtMediaBackend::checkSilence: beginning of silence detected";
            d->m_inSilence = true;
            d->m_silenceTimer.start();
            d->m_normalRate = d->m_player.playbackRate();
        } else if (d->m_silenceTimer.elapsed() > d->m_minSilenceDurationMs && !d->m_isSkippingSilence) {
            qCDebug(QtMediaBackendLog) << "QtMediaBackend::checkSilence: start skipping silence";
            d->m_isSkippingSilence = true;
            d->m_player.setPlaybackRate(d->m_skipRate);
        }
    } else {
        d->m_inSilence = false;
        if (d->m_isSkippingSilence) {
            qCDebug(QtMediaBackendLog) << "QtMediaBackend::checkSilence: stop skipping silence";
            d->m_silenceTimer.invalidate();
            d->m_player.setPlaybackRate(d->m_normalRate);
            // we only reset m_isSkippingSilence now to avoid the rate changed signal to be emitted
            d->m_isSkippingSilence = false;
        }
    }
}

KMediaSession::Error QtMediaBackendPrivate::translateErrorEnum(QMediaPlayer::Error errorEnum)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackendPrivate::translateErrorEnum(" << errorEnum << ")";
    switch (errorEnum) {
    case QMediaPlayer::Error::NoError:
        return KMediaSession::Error::NoError;
    case QMediaPlayer::Error::ResourceError:
        return KMediaSession::Error::ResourceError;
    case QMediaPlayer::Error::FormatError:
        return KMediaSession::Error::FormatError;
    case QMediaPlayer::Error::NetworkError:
        return KMediaSession::Error::NetworkError;
    case QMediaPlayer::Error::AccessDeniedError:
        return KMediaSession::Error::AccessDeniedError;
    default:
        return KMediaSession::Error::NoError;
    }
}

KMediaSession::MediaStatus QtMediaBackendPrivate::translateMediaStatusEnum(QMediaPlayer::MediaStatus mediaEnum)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackendPrivate::translateMediaStatusEnum(" << mediaEnum << ")";
    switch (mediaEnum) {
    case QMediaPlayer::MediaStatus::NoMedia:
        return KMediaSession::MediaStatus::NoMedia;
    case QMediaPlayer::MediaStatus::LoadingMedia:
        return KMediaSession::MediaStatus::LoadingMedia;
    case QMediaPlayer::MediaStatus::LoadedMedia:
        return KMediaSession::MediaStatus::LoadedMedia;
    case QMediaPlayer::MediaStatus::StalledMedia:
        return KMediaSession::MediaStatus::StalledMedia;
    case QMediaPlayer::MediaStatus::BufferingMedia:
        return KMediaSession::MediaStatus::BufferingMedia;
    case QMediaPlayer::MediaStatus::BufferedMedia:
        return KMediaSession::MediaStatus::BufferedMedia;
    case QMediaPlayer::MediaStatus::EndOfMedia:
        return KMediaSession::MediaStatus::EndOfMedia;
    case QMediaPlayer::MediaStatus::InvalidMedia:
        return KMediaSession::MediaStatus::InvalidMedia;
    default:
        return KMediaSession::MediaStatus::NoMedia;
    }
}

KMediaSession::PlaybackState QtMediaBackendPrivate::translatePlaybackStateEnum(QMediaPlayer::PlaybackState playbackStateEnum)
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackendPrivate::translatePlaybackStateEnum(" << playbackStateEnum << ")";

    switch (playbackStateEnum) {
    case QMediaPlayer::PlaybackState::StoppedState:
        return KMediaSession::PlaybackState::StoppedState;
    case QMediaPlayer::PlaybackState::PlayingState:
        return KMediaSession::PlaybackState::PlayingState;
    case QMediaPlayer::PlaybackState::PausedState:
        return KMediaSession::PlaybackState::PausedState;
    default:
        return KMediaSession::PlaybackState::StoppedState;
    }
}

void QtMediaBackendPrivate::parseMetaData()
{
    qCDebug(QtMediaBackendLog) << "QtMediaBackendPrivate::parseMetaData()";

    if (m_KMediaSession->metaData()->title().isEmpty()) {
        m_KMediaSession->metaData()->setTitle(m_player.metaData().stringValue(QMediaMetaData::Title));
    }

    if (m_KMediaSession->metaData()->artist().isEmpty()) {
        m_KMediaSession->metaData()->setArtist(m_player.metaData().stringValue(QMediaMetaData::ContributingArtist));
    }

    if (m_KMediaSession->metaData()->album().isEmpty()) {
        m_KMediaSession->metaData()->setAlbum(m_player.metaData().stringValue(QMediaMetaData::AlbumTitle));
    }
    if (m_KMediaSession->metaData()->artworkUrl().isEmpty()) {
        if (m_player.metaData().value(QMediaMetaData::CoverArtImage).isValid()) {
            imageCacheDir = std::make_unique<QTemporaryDir>();
            if (imageCacheDir->isValid()) {
                QString filePath = imageCacheDir->path() + QStringLiteral("/coverimage");

                bool success = m_player.metaData().value(QMediaMetaData::CoverArtImage).value<QImage>().save(filePath, "PNG");

                if (success) {
                    QString localFilePath = QStringLiteral("file://") + filePath;
                    m_KMediaSession->metaData()->setArtworkUrl(QUrl(localFilePath));
                }
            }
        }
    }
}
