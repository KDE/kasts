/**
 * SPDX-FileCopyrightText: 2021-2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "models/episodemodel.h"

#include "datamanager.h"
#include "fetcher.h"

EpisodeModel::EpisodeModel(QObject *parent)
    : AbstractEpisodeModel(QStringLiteral("SELECT feeduid, name, image, dirname FROM Feeds WHERE Feeds.archived=0;"),
                           QStringLiteral("SELECT * FROM Entries JOIN Feeds ON Feeds.feeduid=Entries.feeduid WHERE Feeds.archived=0 ORDER BY updated DESC;"),
                           QStringLiteral("SELECT * FROM Enclosures JOIN Feeds ON Feeds.feeduid=Enclosures.feeduid "
                                          "WHERE Feeds.archived=0 AND (type LIKE '%audio%' OR type LIKE '%video%') ORDER BY enclosureuid;"),
                           parent)
{
    // When feed is updated or removed, the entire model needs to be reset
    // because we cannot know where the new entries will be inserted into the
    // list (or that maybe even items have been removed.
    connect(&Fetcher::instance(), &Fetcher::feedUpdated, this, &EpisodeModel::feedsChanged);
    connect(&DataManager::instance(), &DataManager::feedsRemoved, this, &EpisodeModel::feedsChanged);
    connect(&DataManager::instance(), &DataManager::feedsArchived, this, &EpisodeModel::feedsChanged);
    connect(&DataManager::instance(), &DataManager::feedsUnarchived, this, &EpisodeModel::feedsChanged);
}

void EpisodeModel::feedsChanged()
{
    beginResetModel();
    updateInternalState();
    endResetModel();
}
