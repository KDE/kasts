/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls

import org.kde.kirigami as Kirigami
import org.kde.ki18n

import org.kde.kasts

Kirigami.ScrollablePage {
    id: root
    title: KI18n.i18nc("@title of page with list of podcast episodes", "Episodes")

    property alias episodeList: episodeList

    LayoutMirroring.enabled: Application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    supportsRefreshing: true
    onRefreshingChanged: {
        if (refreshing) {
            updateAllFeeds.run();
            refreshing = false;
        }
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Find)) {
            searchActionButton.checked = true;
        }
    }

    property list<Kirigami.Action> pageActions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: KI18n.i18n("Refresh All Podcasts")
            onTriggered: root.refreshing = true
        },
        Kirigami.Action {
            id: searchActionButton
            icon.name: "search"
            text: KI18n.i18nc("@action:intoolbar", "Search")
            checkable: true
        }
    ]

    Component.onCompleted: {
        for (let i in episodeList.defaultActionList) {
            pageActions.push(episodeList.defaultActionList[i]);
        }
    }

    Component.onDestruction: {
        KastsState.episodeListFilterType = episodeProxyModel.filterType;
        KastsState.episodeListSortType = episodeProxyModel.sortType;
        KastsState.save();
    }

    actions: pageActions

    header: ColumnLayout {
        spacing: 0

        Loader {
            Layout.fillWidth: true

            active: searchActionButton.checked
            visible: active
            sourceComponent: SearchBar {
                proxyModel: episodeProxyModel
                parentKey: searchActionButton
                placeholderText: KI18n.i18nc("@label:textbox Placeholder text for episode search field", "Search episodes…")
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true

            position: Kirigami.InlineMessage.Header
            type: Kirigami.MessageType.Positive
            visible: episodeList.selectionMode === true
            text: KI18n.i18nc("@info:status", "Selection Mode: Click on items to select or deselect them.")

            actions: [
                Kirigami.Action {
                    icon.name: "dialog-close"
                    text: KI18n.i18nc("@action:button to exit selection mode", "Exit")
                    onTriggered: episodeList.selectionMode = false
                }
            ]
        }
    }

    GenericEntryListView {
        id: episodeList
        anchors.fill: parent
        reuseItems: true

        Kirigami.PlaceholderMessage {
            visible: episodeList.count === 0

            width: Kirigami.Units.gridUnit * 20
            anchors.centerIn: parent

            text: KI18n.i18n("No episodes available")
        }

        model: EpisodeProxyModel {
            id: episodeProxyModel

            // save and restore sort settings
            sortType: KastsState.episodeListSortType

            // save and restore filter settings
            filterType: KastsState.episodeListFilterType

            Component.onCompleted: {
                // setting filter once again to filter after sorting in case
                // the download filter is active, which has its own sorting
                filterType = KastsState.episodeListFilterType;
            }
        }

        delegate: GenericEntryDelegate {
            listViewObject: episodeList
        }

        FilterInlineMessage {
            proxyModel: episodeProxyModel
        }
    }

    ConnectionCheckAction {
        id: updateAllFeeds
    }
}
