/*
 * SPDX-FileCopyrightText: 2025 (c) Pedro Nishiyama <nishiyama.v3@gmail.com>
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "android/androidplayer.h"

#include <QTimer>

#include "android/androidlogging.h"
#include "audiomanager.h"
#include "objectslogging.h"

namespace
{
constexpr QLatin1StringView playbackStateProperty{"PlaybackState"};
constexpr QLatin1StringView positionProperty{"Position"};
constexpr QLatin1StringView metadataProperty{"Metadata"};

constexpr qint64 positionReportIntervalMs = 1000;
} // namespace

AndroidPlayer::AndroidPlayer(QObject *parent)
    : QObject(parent)
{
    m_manageAudioPlayer = static_cast<AudioManager *>(parent);

    QTimer::singleShot(0, this, [this]() {
        initialize();
        qCDebug(kastsAndroid) << "AndroidPlayer: manageAudioPlayer has been set" << m_manageAudioPlayer;
    });

    qCDebug(kastsObjects) << "AndroidPlayer object constructed" << this;
}

AndroidPlayer::~AndroidPlayer() = default;

void AndroidPlayer::initialize()
{
    if (!m_manageAudioPlayer) {
        qCWarning(kastsAndroid) << "AndroidPlayer::initialize() called without an audio player manager";
        return;
    }

    connect(m_manageAudioPlayer, &AudioManager::seek, this, &AndroidPlayer::playerPositionChanged);
    connect(m_manageAudioPlayer, &AudioManager::positionChanged, this, &AndroidPlayer::reportPlayerPosition);
    connect(m_manageAudioPlayer, &AudioManager::statusChanged, this, &AndroidPlayer::playerStatusChanged);
    connect(m_manageAudioPlayer, &AudioManager::playbackStateChanged, this, &AndroidPlayer::playerPlaybackStateChanged);
    connect(m_manageAudioPlayer, &AudioManager::entryuidChanged, this, &AndroidPlayer::playerStatusChanged);
    connect(m_manageAudioPlayer, &AudioManager::durationChanged, this, &AndroidPlayer::playerStatusChanged);

    connect(m_androidplayerjni, &AndroidPlayerJni::Next, this, &AndroidPlayer::next);
    connect(m_androidplayerjni, &AndroidPlayerJni::Previous, this, &AndroidPlayer::previous);
    connect(m_androidplayerjni, &AndroidPlayerJni::FastForward, this, &AndroidPlayer::fastForward);
    connect(m_androidplayerjni, &AndroidPlayerJni::Rewind, this, &AndroidPlayer::rewind);
    connect(m_androidplayerjni, &AndroidPlayerJni::PlayPause, this, &AndroidPlayer::playPause);
    connect(m_androidplayerjni, &AndroidPlayerJni::Play, this, &AndroidPlayer::play);
    connect(m_androidplayerjni, &AndroidPlayerJni::Pause, this, &AndroidPlayer::pause);
    connect(m_androidplayerjni, &AndroidPlayerJni::Stop, this, &AndroidPlayer::stop);
    connect(m_androidplayerjni, &AndroidPlayerJni::Seek, this, &AndroidPlayer::seek);
}

void AndroidPlayer::playerStatusChanged()
{
    if (m_metadataPushScheduled) {
        return;
    }

    m_metadataPushScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        m_metadataPushScheduled = false;
        pushMetadata();
    });
}

void AndroidPlayer::pushMetadata()
{
    const auto status = m_manageAudioPlayer->status();
    if (status != KMediaSession::LoadedMedia && status != KMediaSession::BufferedMedia) {
        return;
    }

    QVariantMap metadata;

    metadata[QStringLiteral("title")] = m_manageAudioPlayer->entryTitle();
    metadata[QStringLiteral("artist")] = m_manageAudioPlayer->entryAuthors();
    metadata[QStringLiteral("albumName")] = m_manageAudioPlayer->entryFeedName();
    metadata[QStringLiteral("albumCover")] = m_manageAudioPlayer->entryImage();
    metadata[QStringLiteral("duration")] = m_manageAudioPlayer->duration();

    AndroidPlayerJni::propertyChanged(metadataProperty, metadata);
    qCDebug(kastsAndroid) << "AndroidPlayer: metadata pushed" << metadata;
}

void AndroidPlayer::playerPlaybackStateChanged()
{
    AndroidPlayerJni::propertyChanged(playbackStateProperty, m_manageAudioPlayer->playbackState());
}

void AndroidPlayer::playerPositionChanged(qint64 position)
{
    m_reportedPosition = position;
    m_positionReportTimer.restart();
    AndroidPlayerJni::propertyChanged(positionProperty, position);
    qCDebug(kastsAndroid) << "AndroidPlayer: position changed" << position;
}

void AndroidPlayer::reportPlayerPosition()
{
    const qint64 position = m_manageAudioPlayer->position();

    if (m_positionReportTimer.isValid() && m_positionReportTimer.elapsed() < positionReportIntervalMs
        && qAbs(position - m_reportedPosition) < positionReportIntervalMs) {
        return;
    }

    playerPositionChanged(position);
}

void AndroidPlayer::next()
{
    m_manageAudioPlayer->next();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::previous()
{
    // not implemented yet
}

void AndroidPlayer::fastForward()
{
    m_manageAudioPlayer->skipForward();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::rewind()
{
    m_manageAudioPlayer->skipBackward();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::playPause()
{
    m_manageAudioPlayer->playPause();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::play()
{
    m_manageAudioPlayer->play();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::pause()
{
    m_manageAudioPlayer->pause();
    playerPositionChanged(m_manageAudioPlayer->position());
}

void AndroidPlayer::stop()
{
    m_manageAudioPlayer->stop();
}

void AndroidPlayer::seek(qlonglong offset)
{
    m_manageAudioPlayer->seek(int(offset));
}
