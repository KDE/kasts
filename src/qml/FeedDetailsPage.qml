/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.ki18n

import org.kde.kasts

Kirigami.ScrollablePage {
    id: root

    LayoutMirroring.enabled: Application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    required property Feed feed

    property AbstractEpisodeProxyModel entriesModel: feed.entriesProxyModel

    property bool showMoreInfo: false

    title: KI18n.i18n("Podcast Details")

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Find)) {
            searchActionButton.checked = true;
        }
    }

    supportsRefreshing: feed.isSubscribed && !feed.archived

    onRefreshingChanged: {
        if (refreshing) {
            updateFeed.run();
        }
    }

    // Overlay dialog box showing options what to do on metered connections
    ConnectionCheckAction {
        id: updateFeed

        function action(): void {
            Fetcher.fetch(root.feed.url);
        }

        function abortAction(): void {
            root.refreshing = false;
        }
    }

    // Make sure that this feed is also showing as "refreshing" on FeedListPage
    Connections {
        target: root.feed
        ignoreUnknownSignals: true
        function onRefreshingChanged(refreshing: bool): void {
            if (!refreshing)
                root.refreshing = refreshing;
        }
    }

    actions: Kirigami.Action {
        id: searchActionButton
        icon.name: "search"
        text: KI18n.i18nc("@action:intoolbar", "Search")
        checkable: true
        enabled: entryList.count > 0
        visible: enabled

        // Make sure to show the searchbar if there is still a searchFilter active
        Component.onCompleted: {
            checked = (entryList.count > 0 ? root.entriesModel.searchFilter != "" : false);
        }
    }

    header: ColumnLayout {
        spacing: 0

        Loader {
            Layout.fillWidth: true

            active: searchActionButton.checked
            visible: active

            sourceComponent: SearchBar {
                proxyModel: root.entriesModel
                parentKey: searchActionButton
                placeholderText: KI18n.i18nc("@label:textbox Placeholder text for episode search field", "Search episodes…")
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true

            position: Kirigami.InlineMessage.Header
            type: Kirigami.MessageType.Positive
            visible: entryList.selectionMode === true
            text: KI18n.i18nc("@info:status", "Selection Mode: Click on items to select or deselect them.")

            actions: [
                Kirigami.Action {
                    icon.name: "dialog-close"
                    text: KI18n.i18nc("@action:button to exit selection mode", "Exit")
                    onTriggered: entryList.selectionMode = false
                }
            ]
        }
    }

    GenericEntryListView {
        id: entryList
        reuseItems: true
        currentIndex: -1
        enableActions: root.feed.isSubscribed

        model: root.entriesModel
        delegate: GenericEntryDelegate {
            listViewObject: entryList
            // no need to show the podcast image or title on every delegate
            // because we're looking at only one podcast right now
            showFeedImage: false
            showFeedTitle: false
            enableActions: root.feed.isSubscribed && !root.feed.archived
        }

        header: ColumnLayout {
            id: headerColumn
            width: entryList.width
            spacing: 0

            Kirigami.Theme.inherit: false
            Kirigami.Theme.colorSet: Kirigami.Theme.Window

            GenericHeader {
                id: headerImage
                Layout.fillWidth: true

                property string authors: root.feed.authors

                image: root.feed.image
                title: root.feed.name
                subtitle: authors ? KI18n.i18nc("by <author(s)>", "by %1", authors) : ""
            }

            // header actions
            Controls.Control {
                Layout.fillWidth: true

                leftPadding: Kirigami.Units.largeSpacing
                rightPadding: Kirigami.Units.largeSpacing
                bottomPadding: Kirigami.Units.smallSpacing
                topPadding: Kirigami.Units.smallSpacing

                background: Rectangle {
                    Kirigami.Theme.inherit: false
                    Kirigami.Theme.colorSet: Kirigami.Theme.Header
                    color: Kirigami.Theme.backgroundColor
                }

                contentItem: Kirigami.ActionToolBar {
                    id: feedToolBar
                    alignment: Qt.AlignLeft
                    background: Item {}

                    // HACK: ActionToolBar loads buttons dynamically, and so the
                    // height calculation changes the position
                    onHeightChanged: entryList.contentY = entryList.originY

                    actions: [
                        Kirigami.Action {
                            visible: root.feed.isSubscribed && !root.feed.archived
                            icon.name: "view-refresh"
                            text: KI18n.i18n("Refresh Podcast")
                            onTriggered: root.refreshing = true
                        },
                        Kirigami.Action {
                            visible: !root.feed.isSubscribed
                            icon.name: "kt-add-feeds"
                            text: KI18n.i18n("Subscribe")
                            onTriggered: {
                                DataManager.addFeed(root.feed.url);
                            }
                        },
                        Kirigami.Action {
                            icon.name: "documentinfo"
                            text: KI18n.i18n("Show Details")
                            checkable: true
                            checked: root.showMoreInfo
                            onCheckedChanged: checked => {
                                root.showMoreInfo = checked;
                            }
                        },
                        Kirigami.Action {
                            visible: root.feed.isSubscribed && !root.feed.archived
                            displayHint: Kirigami.DisplayHint.AlwaysHide
                            icon.name: "archive-insert"
                            text: KI18n.i18nc("@action:intoolbar Action to archive a podcast", "Archive Podcast")
                            onTriggered: {
                                const pageStack = (root.Controls.ApplicationWindow.window as Main).pageStack;
                                while (pageStack.depth > (root.feed.archived ? 2 : 1)) {
                                    if (pageStack.lastItem instanceof FeedDetailsPage) {
                                        if ((pageStack.lastItem as FeedDetailsPage).feed?.feeduid === root.feed.feeduid) {
                                            // We've arrived at this page and popped it, so we stop popping
                                            pageStack.pop();
                                            break;
                                        }
                                    }
                                }
                                DataManager.archiveFeeds([root.feed.feeduid]);
                            }
                        },
                        Kirigami.Action {
                            visible: root.feed.isSubscribed && root.feed.archived
                            displayHint: Kirigami.DisplayHint.AlwaysHide
                            icon.name: "archive-extract"
                            text: KI18n.i18nc("@action:intoolbar Action to restore an archived podcast", "Restore Podcast")
                            onTriggered: {
                                const pageStack = (root.Controls.ApplicationWindow.window as Main).pageStack;
                                while (pageStack.depth > (root.feed.archived ? 2 : 1)) {
                                    if (pageStack.lastItem instanceof FeedDetailsPage) {
                                        if ((pageStack.lastItem as FeedDetailsPage).feed?.feeduid === root.feed.feeduid) {
                                            // We've arrived at this page and popped it, so we stop popping
                                            pageStack.pop();
                                            break;
                                        }
                                    }
                                }
                                DataManager.unarchiveFeeds([root.feed.feeduid]);
                            }
                        },
                        Kirigami.Action {
                            visible: root.feed.isSubscribed
                            displayHint: Kirigami.DisplayHint.AlwaysHide
                            icon.name: "delete"
                            text: KI18n.i18nc("@action:intoolbar on podcast details page", "Remove Podcast")
                            onTriggered: {
                                (Qt.createComponent("org.kde.kasts", "RemoveArchiveRestoreFeedsDialog").createObject(Controls.Overlay.overlay, {
                                        feeduids: [root.feed.feeduid],
                                        archived: root.feed.archived
                                    }) as RemoveArchiveRestoreFeedsDialog).open();
                            }
                        }
                    ]

                    // add the default actions through onCompleted to add them
                    // to the ones defined above
                    Component.onCompleted: {
                        for (let i in entryList.defaultActionList) {
                            feedToolBar.actions.push(entryList.defaultActionList[i]);
                        }
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }

            // podcast description
            Controls.Control {
                Layout.fillWidth: true
                leftPadding: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
                topPadding: Kirigami.Units.largeSpacing
                bottomPadding: Kirigami.Units.largeSpacing

                // HACK: opening more info changes the position of the header
                onHeightChanged: entryList.contentY = entryList.originY

                background: Rectangle {
                    color: Kirigami.Theme.backgroundColor
                }

                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        textFormat: root.showMoreInfo ? TextEdit.RichText : Text.StyledText
                        maximumLineCount: root.showMoreInfo ? undefined : 2
                        elide: Text.ElideRight
                        text: root.feed.description
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize
                        wrapMode: Text.WordWrap
                        color: Kirigami.Theme.textColor
                        lineHeight: 1.2
                    }

                    RowLayout {
                        id: feedUrlLayout
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: Kirigami.Units.smallSpacing
                        visible: root.showMoreInfo
                        Controls.Label {
                            Layout.alignment: Qt.AlignTop
                            textFormat: TextEdit.RichText
                            text: KI18n.i18n("Podcast URL:")
                            wrapMode: TextEdit.Wrap
                        }
                        Kirigami.UrlButton {
                            id: feedUrl
                            Layout.alignment: Qt.AlignTop
                            url: root.feed.url
                            wrapMode: TextEdit.Wrap
                            horizontalAlignment: Text.AlignLeft
                            Layout.fillWidth: true
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        visible: root.showMoreInfo
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label {
                            Layout.alignment: Qt.AlignTop
                            textFormat: TextEdit.RichText
                            text: KI18n.i18n("Weblink:")
                            wrapMode: TextEdit.Wrap
                        }

                        Kirigami.UrlButton {
                            Layout.alignment: Qt.AlignTop
                            url: root.feed.link
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                        }
                    }
                    Kirigami.SelectableLabel {
                        Layout.alignment: Qt.AlignTop
                        Layout.fillWidth: true
                        visible: root.feed.isSubscribed && root.showMoreInfo

                        selectByMouse: !Kirigami.Settings.isMobile
                        textFormat: TextEdit.RichText
                        text: root.feed.isSubscribed ? KI18n.i18n("Subscribed since: %1", root.feed.subscribed.toLocaleString(Qt.locale(), Locale.ShortFormat)) : ""
                        wrapMode: Text.WordWrap
                    }
                    Kirigami.SelectableLabel {
                        Layout.alignment: Qt.AlignTop
                        Layout.fillWidth: true
                        visible: root.showMoreInfo

                        selectByMouse: !Kirigami.Settings.isMobile
                        textFormat: TextEdit.RichText
                        text: KI18n.i18n("Last updated: %1", root.feed.lastUpdated.toLocaleString(Qt.locale(), Locale.ShortFormat))
                        wrapMode: Text.WordWrap
                    }
                    Kirigami.SelectableLabel {
                        Layout.alignment: Qt.AlignTop
                        Layout.fillWidth: true
                        visible: root.showMoreInfo

                        selectByMouse: !Kirigami.Settings.isMobile
                        textFormat: TextEdit.RichText
                        text: KI18n.i18np("1 Episode", "%1 Episodes", root.feed.entryCount) + (root.feed.isSubscribed ? ", " + KI18n.i18np("1 Unplayed", "%1 Unplayed", root.feed.unreadCount) : "")
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }
        }

        Item {
            visible: entryList.count === 0
            height: parent.height - (parent.headerItem ? parent.headerItem.height : 0)
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: Kirigami.Units.gridUnit * 20

                text: KI18n.i18n("No episodes available")
            }
        }

        FilterInlineMessage {
            proxyModel: root.entriesModel
        }
    }
}
