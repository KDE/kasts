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
import org.kde.kirigamiaddons.components as AddonComponents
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
    required property bool archived
    required property var model

    required property FeedListGridView listView
    required property int index
    required property int cardSize
    required property int cardMargin

    readonly property int feedSorting: listView.model.sortType
    readonly property int countProperty: {
        if (archived) {
            return 0;
        } else {
            switch (listView.model.countProperty) {
            case FeedsProxyModel.CountType.None:
                return 0;
            case FeedsProxyModel.CountType.Auto:
                return (feedSorting === FeedsProxyModel.UnreadDescending || feedSorting === FeedsProxyModel.UnreadAscending || feedSorting === FeedsProxyModel.NameAscending || feedSorting === FeedsProxyModel.NameDescending) ? unreadCount : ((feedSorting === FeedsProxyModel.NewDescending || feedSorting === FeedsProxyModel.NewAscending) ? newCount : ((feedSorting === FeedsProxyModel.FavoriteDescending || feedSorting === FeedsProxyModel.FavoriteAscending) ? favoriteCount : 0));
            case FeedsProxyModel.CountType.Unread:
                return unreadCount;
            case FeedsProxyModel.CountType.New:
                return newCount;
            case FeedsProxyModel.CountType.Favorite:
                return favoriteCount;
            default:
                return 0;
            }
        }
    }
    readonly property int borderWidth: 1

    readonly property bool selected: {
        // using these parameters in this function to have the selection updated
        // when they change; i.e. create a binding
        void feeduid; // needed when layout changes
        void listView.selectionModel.selection; // needed when the selection changes
        void index; // needed when the delegate moves
        return listView.selectionModel.rowIntersectsSelection(index);
    }

    // disable hover on tablet and mobile; this makes it consistent with other
    // Kirigami components like RoundedItemDelegate
    hoverEnabled: !Kirigami.Settings.hasTransientTouchInput

    highlighted: selected
    implicitWidth: root.cardSize + 2 * root.cardMargin
    implicitHeight: root.cardSize + 2 * root.cardMargin

    function delegateTapped(): void {
        const modelIndex = root.listView.model.index(root.index, 0);
        const flags = (root.listView.selectionMode ? ItemSelectionModel.Toggle : ItemSelectionModel.ClearAndSelect) | ItemSelectionModel.Rows;
        root.listView.selectionModel.select(modelIndex, flags);
        root.listView.currentIndex = root.index;
        forceActiveFocus();

        if (!root.listView.selectionMode) {
            openPodcast();
        }
    }

    Controls.ToolTip.visible: hovered
    Controls.ToolTip.text: name
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.onPressAction: {
        delegateTapped();
    }
    Keys.onReturnPressed: delegateTapped()

    function openPodcast(): void {
        var appPageStack = (Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
        if (appPageStack.depth > (archived ? 2 : 1))
            appPageStack.pop();
        appPageStack.push(Qt.createComponent("org.kde.kasts", "FeedDetailsPage"), {
            feed: DataManager.getFeed(feeduid)
        });
    }

    background: Rectangle {
        // Background for highlighted / hovered / active items
        anchors.fill: parent
        color: "transparent"

        Rectangle {
            id: background
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing * 0.5
            radius: Kirigami.Units.smallSpacing
            readonly property bool isCurrent: root.listView.currentIndex === root.index
            color: root.highlighted ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, isCurrent ? 0.7 : 0.5) : isCurrent ? Kirigami.Theme.activeBackgroundColor : Kirigami.Theme.backgroundColor
            border.color: root.listView.currentIndex === root.index ? Kirigami.Theme.highlightColor : color
            border.width: root.borderWidth

            Rectangle {
                id: hoverBackground
                anchors.fill: parent
                radius: Kirigami.Units.smallSpacing
                visible: !Kirigami.Settings.tabletMode && root.hoverEnabled
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.30)
                opacity: (root.hovered) ? 0.5 : 0
            }
        }

        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            anchors.margins: root.cardMargin
            color: Kirigami.Theme.backgroundColor

            radius: Kirigami.Units.smallSpacing

            shadow.size: root.cardMargin
            shadow.color: Qt.rgba(0.0, 0.0, 0.0, 0.25)
            shadow.yOffset: root.borderWidth * 3

            border.width: root.borderWidth
            border.color: Qt.tint(Kirigami.Theme.textColor, Qt.rgba(color.r, color.g, color.b, 0.6))
        }
    }

    contentItem: FocusScope {
        id: mainContent
        anchors.fill: parent
        anchors.margins: root.cardMargin + root.borderWidth
        implicitWidth: root.cardSize - 2 * root.borderWidth
        implicitHeight: root.cardSize - 2 * root.borderWidth

        TapHandler {
            id: shiftHandler

            acceptedModifiers: Qt.ShiftModifier

            onTapped: eventPoint => {
                const modelIndex = root.listView.model.index(root.index, 0);

                root.listView.ongoingSelection = true;
                root.listView.selectionModel.select(root.listView.model.createSelection(modelIndex.row, root.listView.selectionModel.currentIndex.row), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
                root.listView.ongoingSelection = false;
            }
        }

        TapHandler {
            id: controlHandler

            acceptedModifiers: Qt.ControlModifier

            onTapped: eventPoint => {
                const modelIndex = root.listView.model.index(root.index, 0);

                root.listView.selectionModel.select(modelIndex, ItemSelectionModel.Toggle | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
            }
        }

        TapHandler {
            id: tapHandler

            acceptedModifiers: Qt.NoModifier
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            exclusiveSignals: Kirigami.Settings.isMobile ? (TapHandler.SingleTap | TapHandler.DoubleTap) : TapHandler.NotExclusive

            onSingleTapped: (eventPoint, button) => {
                // Keep track of (currently) selected items
                const modelIndex = root.listView.model.index(root.index, 0);
                const flags = (root.listView.selectionMode ? ItemSelectionModel.Toggle : ItemSelectionModel.ClearAndSelect) | ItemSelectionModel.Rows;

                if (root.listView.selectionModel.isSelected(modelIndex) && button == Qt.RightButton) {
                    const item = root.listView.contextMenu.createObject(root.Controls.Overlay.overlay);
                    (item as AddonComponents.ConvergentContextMenu).popup();
                } else if (button == Qt.RightButton) {
                    // This item is right-clicked, but isn't selected
                    root.listView.selectionModel.select(modelIndex, flags);
                    root.listView.currentIndex = root.index;
                    const item = root.listView.contextMenu.createObject(root.Controls.Overlay.overlay);
                    (item as AddonComponents.ConvergentContextMenu).popup();
                } else if (button == Qt.LeftButton || button == Qt.NoButton) {
                    root.delegateTapped();
                }
            }

            onLongPressed: {
                const modelIndex = root.listView.model.index(root.index, 0);
                const flags = (root.listView.selectionMode ? ItemSelectionModel.Toggle : ItemSelectionModel.ClearAndSelect) | ItemSelectionModel.Rows;

                if (!root.listView.selectionModel.isSelected(modelIndex)) {
                    // This item is right-clicked, but isn't selected
                    root.listView.selectionModel.select(modelIndex, flags);
                    root.listView.currentIndex = root.index;
                }
                const item = root.listView.contextMenu.createObject(root.Controls.Overlay.overlay);
                (item as AddonComponents.ConvergentContextMenu).popup();
            }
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
            visible: root.countProperty > 0 && root.listView.model.countProperty !== FeedsProxyModel.CountType.None
            anchors.top: img.top
            anchors.right: img.right
            width: Math.max(actionsButton.width, countLabel.width)
            height: actionsButton.height
            color: Qt.lighter(Kirigami.Theme.highlightColor, 1.3)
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
            onClicked: {
                const modelIndex = root.listView.model.index(root.index, 0);
                root.listView.selectionModel.select(modelIndex, ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
                root.listView.currentIndex = root.index;
                const item = root.listView.contextMenu.createObject(root.Controls.Overlay.overlay);
                (item as AddonComponents.ConvergentContextMenu).popup();
            }
        }

        // Make it possible to select this item by single-tapping the image

        Rectangle {
            visible: hoverHandler.hovered
            anchors.fill: parent
            color: "black"
            opacity: 0.4
            radius: img.absoluteRadius
        }

        Rectangle {
            anchors.fill: selectIcon
            visible: selectIcon.visible
            color: Kirigami.Theme.backgroundColor
            radius: actionsRectangle.radius
        }

        Kirigami.Icon {
            id: selectIcon
            anchors.left: img.left
            anchors.top: img.top
            anchors.margins: 0
            visible: root.hovered
            source: root.selected ? "emblem-remove" : "emblem-added"
            enabled: hoverHandler.hovered || root.listView.selectionMode
            width: actionsRectangle.width
            height: width

            HoverHandler {
                id: hoverHandler
            }

            TapHandler {
                acceptedModifiers: Qt.NoModifier
                // grab exclusive hold of the tap if it's within the image
                gesturePolicy: TapHandler.WithinBounds

                onTapped: eventPoint => {
                    const modelIndex = root.listView.model.index(root.index, 0);
                    root.listView.currentIndex = root.index;
                    root.listView.selectionModel.select(modelIndex, ItemSelectionModel.Toggle | ItemSelectionModel.Rows);
                }
            }
        }
    }
}
