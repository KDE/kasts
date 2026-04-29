/**
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include <QItemSelectionModel>
#include <QObject>
#include <QQmlEngine>

class EpisodeSelectionModel : public QItemSelectionModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool hasNew MEMBER m_hasNew NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasNotNew MEMBER m_hasNotNew NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasFavorite MEMBER m_hasFavorite NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasNotFavorite MEMBER m_hasNotFavorite NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasPlayed MEMBER m_hasPlayed NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasNotPlayed MEMBER m_hasNotPlayed NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasQueued MEMBER m_hasQueued NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasNotQueued MEMBER m_hasNotQueued NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasDownloaded MEMBER m_hasDownloaded NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasNotDownloaded MEMBER m_hasNotDownloaded NOTIFY selectionUpdated)
    Q_PROPERTY(bool hasDownloading MEMBER m_hasDownloading NOTIFY selectionUpdated)
    // TODO: correct signals for downloaded status and queued status

public:
    explicit EpisodeSelectionModel(QObject *parent = nullptr);
    ~EpisodeSelectionModel();

    Q_INVOKABLE void addToSelection(int rowa, int rowb, QItemSelectionModel::SelectionFlags flags);
    Q_INVOKABLE void updateSelectionStatus();

Q_SIGNALS:
    void selectionUpdated();

protected:
    bool m_hasNew = false;
    bool m_hasNotNew = false;
    bool m_hasFavorite = false;
    bool m_hasNotFavorite = false;
    bool m_hasPlayed = false;
    bool m_hasNotPlayed = false;
    bool m_hasQueued = false;
    bool m_hasNotQueued = false;
    bool m_hasNotDownloaded = false;
    bool m_hasDownloaded = false;
    bool m_hasDownloading = false;

    bool m_hasStreamable = false;
};
