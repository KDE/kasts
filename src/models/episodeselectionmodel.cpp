/**
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "models/episodeselectionmodel.h"

#include <QItemSelectionModel>
#include <QModelIndex>

#include "abstractepisodemodel.h"
#include "datatypes.h"
#include "objectslogging.h"

EpisodeSelectionModel::EpisodeSelectionModel(QObject *parent)
    : QItemSelectionModel(nullptr, parent)
{
    connect(this, &QItemSelectionModel::selectionChanged, this, &EpisodeSelectionModel::updateSelectionStatus);
    connect(this, &QItemSelectionModel::currentRowChanged, this, [this]() {
        if (!hasSelection()) {
            updateSelectionStatus();
        }
    });

    qCDebug(kastsObjects) << "EpisodeSelectionModel constructed" << this;
}

EpisodeSelectionModel::~EpisodeSelectionModel()
{
    qCDebug(kastsObjects) << "EpisodeSelectionModel destructed" << this;
}

void EpisodeSelectionModel::addToSelection(int rowa, int rowb, QItemSelectionModel::SelectionFlags flags)
{
    if (model()) {
        select(QItemSelection(model()->index(rowa, 0), model()->index(rowb, 0)), flags);
    }
}

void EpisodeSelectionModel::updateSelectionStatus()
{
    // TODO: set a cutoff in maximum number of selected items to avoid iterating
    // over thousands.  In that case we should set all to "true". It's a matter
    // of timing how long this takes to set that upper limit.

    m_hasNew = false;
    m_hasNotNew = false;
    m_hasFavorite = false;
    m_hasNotFavorite = false;
    m_hasPlayed = false;
    m_hasNotPlayed = false;
    m_hasQueued = false;
    m_hasNotQueued = false;
    m_hasDownloaded = false;
    m_hasNotDownloaded = false;
    m_hasDownloading = false;

    if (model()) {
        if (hasSelection()) {
            for (const auto index : selectedIndexes()) {
                m_hasNew |= index.data(AbstractEpisodeModel::NewRole).toBool();
                m_hasNotNew |= !index.data(AbstractEpisodeModel::NewRole).toBool();
                m_hasFavorite |= index.data(AbstractEpisodeModel::FavoriteRole).toBool();
                m_hasNotFavorite |= !index.data(AbstractEpisodeModel::FavoriteRole).toBool();
                m_hasPlayed |= index.data(AbstractEpisodeModel::ReadRole).toBool();
                m_hasNotPlayed |= !index.data(AbstractEpisodeModel::ReadRole).toBool();
                m_hasQueued |= index.data(AbstractEpisodeModel::QueueStatusRole).toBool();
                m_hasNotQueued |= !index.data(AbstractEpisodeModel::QueueStatusRole).toBool();
                switch (index.data(AbstractEpisodeModel::EnclosureStatusRole).toInt()) {
                case DataTypes::EnclosureStatus::Downloaded:
                    m_hasDownloaded = true;
                    break;
                case DataTypes::EnclosureStatus::Downloadable:
                    m_hasNotDownloaded = true;
                    break;
                case DataTypes::EnclosureStatus::PartiallyDownloaded:
                    m_hasDownloaded = true;
                    m_hasNotDownloaded = true;
                    break;
                case DataTypes::EnclosureStatus::Downloading:
                case DataTypes::EnclosureStatus::Queued:
                    m_hasDownloading = true;
                }

                if (m_hasNew && m_hasNotNew && m_hasFavorite && m_hasNotFavorite && m_hasPlayed && m_hasNotPlayed && m_hasQueued && m_hasNotQueued
                    && m_hasDownloaded && m_hasNotDownloaded && m_hasDownloading) {
                    // no need to continue, we have found an item with each status
                    break;
                }
            }
        }
    }

    Q_EMIT selectionUpdated();
}
