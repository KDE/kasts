/**
 * SPDX-FileCopyrightText: 2025 (c) Pedro Nishiyama <nishiyama.v3@gmail.com>
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "androidplayerjni.h"

#include <QElapsedTimer>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include "audiomanager.h"

class AndroidPlayer : public QObject
{
    Q_OBJECT

public:
    explicit AndroidPlayer(QObject *parent = nullptr);
    ~AndroidPlayer() override;

public Q_SLOTS:
    void initialize();

Q_SIGNALS:
    void audioPlayerManagerChanged();

private Q_SLOTS:
    void playerStatusChanged();
    void playerPlaybackStateChanged();
    void playerPositionChanged(qint64 position);
    void reportPlayerPosition();
    void next();
    void previous();
    void fastForward();
    void rewind();
    void playPause();
    void play();
    void pause();
    void stop();
    void seek(qlonglong offset);

private:
    void pushMetadata();

    AndroidPlayerJni *m_androidplayerjni = &AndroidPlayerJni::GetInstance();

    AudioManager *m_manageAudioPlayer = nullptr;

    QElapsedTimer m_positionReportTimer;
    qint64 m_reportedPosition = 0;
    bool m_metadataPushScheduled = false;
};
