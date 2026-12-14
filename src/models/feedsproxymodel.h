/**
 * SPDX-FileCopyrightText: 2021 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include <QItemSelection>
#include <QModelIndex>
#include <QQmlEngine>
#include <QSortFilterProxyModel>
#include <QString>

#include "models/feedsmodel.h"

class Entry;

class FeedsProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum SortType {
        UnreadDescending,
        UnreadAscending,
        NewDescending,
        NewAscending,
        FavoriteDescending,
        FavoriteAscending,
        NameAscending,
        NameDescending,
    };
    Q_ENUM(SortType)

    enum CountType {
        None,
        Auto,
        Unread,
        New,
        Favorite,
    };
    Q_ENUM(CountType)

    Q_PROPERTY(bool archived READ archived WRITE setArchived NOTIFY archivedChanged REQUIRED)
    Q_PROPERTY(QString searchFilter READ searchFilter WRITE setSearchFilter NOTIFY searchFilterChanged)
    Q_PROPERTY(SortType sortType READ sortType WRITE setSortType NOTIFY sortTypeChanged)

    explicit FeedsProxyModel(QObject *parent = nullptr);

    bool archived() const;
    void setArchived(const bool archived);

    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

    QString searchFilter() const;
    SortType sortType() const;

    void setSearchFilter(const QString &searchString);
    void setSortType(const SortType type);

    Q_INVOKABLE QString getSortName(SortType type) const;
    Q_INVOKABLE QString getSortIconName(SortType type) const;

    Q_INVOKABLE QString getCountName(CountType type) const;

    Q_INVOKABLE QItemSelection createSelection(int rowa, int rowb);

Q_SIGNALS:
    void archivedChanged(const bool archived);
    void searchFilterChanged(const QString &searchString);
    void sortTypeChanged(const SortType type);

private:
    FeedsModel *m_feedsModel = nullptr;

    bool m_archived;
    QString m_searchFilter;
    SortType m_currentSort = SortType::UnreadDescending;
};

Q_DECLARE_METATYPE(FeedsProxyModel::SortType)
