/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQml.Models

import org.kde.kirigami as Kirigami
import org.kde.ki18n

import org.kde.kasts

Controls.ItemDelegate {
    id: root

    required property int feeduid
    required property string name
    required property string url
    required property string link
    required property string description
    required property string authors
    required property string image
    required property bool isSubscribed
    required property date subscribed
    required property date lastUpdated
    required property int entryCount
    required property int unreadCount
    required property int newCount
    required property int favoriteCount
    required property bool refreshing
    required property var model

    required property FeedListGridView listView
    required property int index
    required property int cardSize
    required property int cardMargin

    readonly property int feedSorting: listView.model.sortType
    readonly property int countProperty: (feedSorting === FeedsProxyModel.UnreadDescending || feedSorting === FeedsProxyModel.UnreadAscending || feedSorting === FeedsProxyModel.NameAscending || feedSorting === FeedsProxyModel.NameDescending) ? unreadCount : ((feedSorting === FeedsProxyModel.NewDescending || feedSorting === FeedsProxyModel.NewAscending) ? newCount : ((feedSorting === FeedsProxyModel.FavoriteDescending || feedSorting === FeedsProxyModel.FavoriteAscending) ? favoriteCount : 0))
    readonly property int borderWidth: 1

    readonly property bool selected: {
        // using these parameters in this function to have the selection updated
        // when they change; i.e. create a binding
        void feeduid; // needed when layout changes
        void listView.selectionModel.selection; // needed when the selection changes
        void index; // needed when the delegate moves
        return listView.selectionModel.rowIntersectsSelection(index);
    }
    readonly property color activeBackgroundColor: Qt.lighter(Kirigami.Theme.highlightColor, 1.3)

    highlighted: selected
    implicitWidth: root.cardSize + 2 * root.cardMargin
    implicitHeight: root.cardSize + 2 * root.cardMargin

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.onPressAction: {
        clicked();
    }
    Keys.onReturnPressed: clicked()

    function openPodcast(): void {
        (Controls.ApplicationWindow.window as Main).lastFeeduid = root.feeduid;
        var appPageStack = (Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
        if (appPageStack.depth > 1)
            appPageStack.pop();
        appPageStack.push(Qt.createComponent("org.kde.kasts", "FeedDetailsPage"), {
            feed: DataManager.getFeed(feeduid)
        });
    }

    background: Rectangle {
        // Background for highlighted / hovered / active items
        anchors.fill: parent

        Rectangle {
            id: background
            anchors.fill: parent
            color: root.checked || root.highlighted ? root.activeBackgroundColor : Kirigami.Theme.backgroundColor

            Rectangle {
                id: internal
                property bool indicateActiveFocus: root.pressed || Kirigami.Settings.tabletMode || root.activeFocus || (root.ListView.view ? root.ListView.view.activeFocus : false)
                anchors.fill: parent
                visible: !Kirigami.Settings.tabletMode && root.hoverEnabled
                color: root.hovered && !indicateActiveFocus ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.30) : root.activeBackgroundColor
                opacity: (root.hovered || root.highlighted || root.activeFocus) && !root.pressed ? 0.5 : 0
            }
        }

        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            anchors.margins: root.cardMargin
            color: Kirigami.Theme.backgroundColor

            radius: Kirigami.Units.smallSpacing

            shadow.size: root.cardMargin
            shadow.color: Qt.rgba(0.0, 0.0, 0.0, 0.25)
            shadow.yOffset: root.borderWidth * 2

            border.width: root.borderWidth
            border.color: Qt.tint(Kirigami.Theme.textColor, Qt.rgba(color.r, color.g, color.b, 0.6))
        }
    }

    contentItem: MouseArea {
        id: mouseArea
        anchors.fill: parent
        anchors.margins: root.cardMargin + root.borderWidth
        implicitWidth: root.cardSize - 2 * root.borderWidth
        implicitHeight: root.cardSize - 2 * root.borderWidth

        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            // Keep track of (currently) selected items
            const modelIndex = root.listView.model.index(root.index, 0);

            if (root.listView.selectionModel.isSelected(modelIndex) && mouse.button == Qt.RightButton) {
                root.listView.contextMenu.popup();
            } else if (mouse.modifiers & Qt.ShiftModifier) {
                // Have to take a detour through c++ since selecting large sets
                // in QML is extremely slow
                root.listView.ongoingSelection = true;
                root.listView.selectionModel.select(root.listView.model.createSelection(modelIndex.row, root.listView.selectionModel.currentIndex.row), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
                root.listView.ongoingSelection = false;
            } else if (mouse.modifiers & Qt.ControlModifier) {
                root.listView.selectionModel.select(modelIndex, ItemSelectionModel.Toggle | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
            } else if (mouse.button == Qt.LeftButton) {
                root.listView.currentIndex = root.index;
                root.listView.selectionModel.select(modelIndex, ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
                root.clicked();
            } else if (mouse.button == Qt.RightButton) {
                // This item is right-clicked, but isn't selected
                root.listView.selectionModel.select(modelIndex, ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
                root.listView.contextMenu.popup();
            }
        }

        onPressAndHold: {
            var modelIndex = (root.listView.model as FeedsProxyModel).index(root.index, 0);
            root.listView.selectionModel.select(modelIndex, ItemSelectionModel.Toggle | ItemSelectionModel.Rows);
        }

        ImageWithFallback {
            id: img
            anchors.fill: parent
            imageSource: root.image
            imageTitle: root.name
            imageResize: false // no "stuttering" on resizing the window
            isLoading: root.refreshing
            absoluteRadius: Kirigami.Units.smallSpacing - root.borderWidth
        }

        Rectangle {
            id: countRectangle
            visible: root.countProperty > 0
            anchors.top: img.top
            anchors.right: img.right
            width: Math.max(actionsButton.width, countLabel.width)
            height: actionsButton.height
            color: root.activeBackgroundColor
            radius: Kirigami.Units.smallSpacing - 2 * root.borderWidth
        }

        Controls.Label {
            id: countLabel
            visible: root.countProperty > 0
            anchors.centerIn: countRectangle
            anchors.margins: Kirigami.Units.smallSpacing
            text: root.countProperty
            font.bold: true
            color: Kirigami.Theme.highlightedTextColor
        }

        Rectangle {
            id: actionsRectangle
            anchors.fill: actionsButton
            color: "black"
            opacity: 0.5
            radius: Kirigami.Units.smallSpacing - 2 * root.borderWidth
        }

        Controls.Button {
            id: actionsButton
            anchors.right: img.right
            anchors.bottom: img.bottom
            anchors.margins: 0
            padding: 0
            flat: true
            icon.name: "overflow-menu"
            icon.color: "white"
            onClicked: actionOverlay.open()
        }
    }

    onClicked: openPodcast()

    Controls.ToolTip.visible: hovered
    Controls.ToolTip.text: name
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay

    Kirigami.MenuDialog {
        id: actionOverlay
        // parent: applicationWindow().overlay
        showCloseButton: true

        title: root.name

        actions: [
            Kirigami.Action {
                onTriggered: {
                    var appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
                    while (appPageStack.depth > 1)
                        appPageStack.pop();
                    appPageStack.push(Qt.createComponent("org.kde.kasts", "FeedDetailsPage"), {
                        feed: DataManager.getFeed(root.feeduid)
                    });
                }
                icon.name: "documentinfo"
                text: KI18n.i18n("Podcast Details")
            },
            Kirigami.Action {
                onTriggered: {
                    var appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
                    if (root.feeduid === (root.Controls.ApplicationWindow.window as Main).lastFeeduid)
                        while (appPageStack.depth > 1)
                            appPageStack.pop();
                    DataManager.removeFeeds([root.feeduid]);
                }
                icon.name: "delete"
                text: KI18n.i18n("Remove Podcast")
            }
        ]
    }
}
