/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQml.Models

import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Addons
import org.kde.ki18n

import org.kde.kasts

GridView {
    id: root
    clip: true

    property int minimumCardSize: Kirigami.Units.gridUnit * 8
    property int cardMargin: Kirigami.Units.largeSpacing * 1.5
    // In order to account for the scrollbar popping up and creating a
    // binding loop, we calculate the number of columns and card width based
    // on the total width of the page itself rather than the width left for
    // the GridView, and then subtract some space
    property int availableWidth: root.width - !Kirigami.Settings.isMobile * Kirigami.Units.gridUnit * 1.3

    // TODO: get proper width for scrollbar rather than hardcoding it

    property int columns: Math.max(1, Math.floor(availableWidth / (minimumCardSize + 2 * cardMargin)))

    cellWidth: availableWidth / columns
    cellHeight: availableWidth / columns

    delegate: FeedListDelegate {
        cardSize: root.availableWidth / root.columns - 2 * root.cardMargin
        cardMargin: root.cardMargin
        listView: root as FeedListGridView
    }

    property ItemSelectionModel selectionModel: ItemSelectionModel {
        model: root.model
    }

    property bool selectionMode: false
    property bool ongoingSelection: false // to keep track of an ongoing shift-selection
    property int ongoingSelectionStartIndex: -1
    currentIndex: -1
    onCurrentIndexChanged: {
        // keep the currentItem on the selectionModel in sync
        selectionModel.setCurrentIndex(model.index(currentIndex, 0), ItemSelectionModel.NoUpdate);

        // keep track of the start for a shift-selection
        if (!ongoingSelection) {
            ongoingSelectionStartIndex = currentIndex;
        }
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.SelectAll)) {
            root.selectionModel.select(model.index(0, 0), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Columns);
            return;
        }
        switch (event.key) {
        case Qt.Key_Escape:
            if (root.selectionMode) {
                root.selectionMode = false;
                event.accepted = true;
            } else {
                root.selectionModel.clearSelection();
            }
            return;
        case Qt.Key_Left:
            selectRelative(-1, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_Right:
            selectRelative(1, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_Up:
            selectRelative(-columns, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_Down:
            selectRelative(columns, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_PageUp:
            {
                const targetIndex = Math.min(Math.max(0, indexAt(0, contentY + 1)), count - 1);
                if (currentIndex > -1) {
                    selectRelative(targetIndex - currentIndex, event.modifiers == Qt.ShiftModifier);
                    currentIndex = targetIndex;
                }
                positionViewAtIndex(targetIndex, ListView.End);
                event.accepted = true;
            }
            return;
        case Qt.Key_PageDown:
            {
                const targetIndex = Math.min(Math.max(0, indexAt(0, contentY + height - 1)), count - 1);
                if (currentIndex > -1) {
                    selectRelative(targetIndex - currentIndex, event.modifiers == Qt.ShiftModifier);
                    currentIndex = targetIndex;
                }
                positionViewAtIndex(targetIndex, ListView.Beginning);
                event.accepted = true;
            }
            return;
        case Qt.Key_Home:
            if (currentIndex > -1) {
                selectRelative(-currentIndex, event.modifiers == Qt.ShiftModifier);
                currentIndex = 0;
            }
            positionViewAtBeginning();
            event.accepted = true;
            return;
        case Qt.Key_End:
            if (currentIndex > -1) {
                selectRelative(count - 1 - currentIndex, event.modifiers == Qt.ShiftModifier);
                currentIndex = count - 1;
            }
            positionViewAtEnd();
            event.accepted = true;
            return;
        default:
            break;
        }
    }

    function selectRelative(delta: int, append: bool): void {
        // This is only used for selection; ListView will increment/decrement
        // the currentIndex when arrow keys are used.  The update of
        // currentIndex only happens after this function has been called.
        root.ongoingSelection = append;

        var nextRow = root.currentIndex + delta;
        if (nextRow < 0 || nextRow > count - 1) {
            nextRow = root.currentIndex;
        }

        if (append) {
            root.selectionModel.select(root.model.createSelection(nextRow, root.ongoingSelectionStartIndex), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
        } else {
            if (!root.selectionMode) {
                root.selectionModel.select(root.model.index(nextRow, 0), ItemSelectionModel.ClearAndSelect);
            }
        }
    }

    Addons.FloatingButton {
        anchors {
            right: root.right
            rightMargin: Kirigami.Units.largeSpacing
            bottom: root.bottom
            bottomMargin: Kirigami.Units.largeSpacing
        }

        visible: Kirigami.Settings.isMobile && !root.model.archived && root.count > 0
        action: Kirigami.Action {
            text: KI18n.i18nc("@title of page to add new podcasts", "Add Podcasts")
            icon.name: "list-add"
            onTriggered: (root.Controls.ApplicationWindow.window as Main).pushPage("AddFeedPage")
        }
    }

    // For lack of a better place, we put generic entry list actions here so
    // they can be re-used across the different ListViews.
    property Kirigami.Action selectAllAction: Kirigami.Action {
        icon.name: "edit-select-all"
        text: KI18n.i18nc("@action:intoolbar", "Select All")
        visible: true
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: {
            root.selectionModel.select(root.model.index(0, 0), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Columns);
        }
    }

    property Kirigami.Action selectNoneAction: Kirigami.Action {
        icon.name: "edit-select-none"
        text: KI18n.i18nc("@action:intoolbar", "Deselect All")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: root.selectionModel.hasSelection
        onTriggered: {
            root.selectionModel.clearSelection();
        }
    }

    property Kirigami.Action archiveFeedAction: Kirigami.Action {
        icon.name: "archive-insert"
        text: KI18n.i18ncp("@action:intoolbar", "Archive Podcast", "Archive Podcasts", root.selectionModel.selectedIndexes.length)
        visible: root.selectionModel.hasSelection && !root.model.archived
        onTriggered: {
            var feeduids = [];
            for (let i in root.selectionModel.selectedIndexes) {
                feeduids[i] = root.model.data(root.selectionModel.selectedIndexes[i], FeedsModel.FeeduidRole);
            }
            const appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
            while (appPageStack.depth > (root.model.archived ? 2 : 1))
                appPageStack.pop();
            DataManager.archiveFeeds(feeduids);
        }
    }

    property Kirigami.Action restoreFeedAction: Kirigami.Action {
        icon.name: "archive-extract"
        text: KI18n.i18ncp("@action:intoolbar", "Restore Podcast", "Restore Podcasts", root.selectionModel.selectedIndexes.length)
        visible: root.selectionModel.hasSelection && root.model.archived
        onTriggered: {
            var feeduids = [];
            for (let i in root.selectionModel.selectedIndexes) {
                feeduids[i] = root.model.data(root.selectionModel.selectedIndexes[i], FeedsModel.FeeduidRole);
            }
            const appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
            while (appPageStack.depth > (root.model.archived ? 2 : 1))
                appPageStack.pop();
            DataManager.unarchiveFeeds(feeduids);
        }
    }

    property Kirigami.Action deleteFeedAction: Kirigami.Action {
        icon.name: "delete"
        text: KI18n.i18ncp("@action:intoolbar on podcast subscription list", "Remove Podcast", "Remove Podcasts", root.selectionModel.selectedIndexes.length)
        visible: root.selectionModel.hasSelection
        onTriggered: {
            var feeduids = [];
            for (let i in root.selectionModel.selectedIndexes) {
                feeduids[i] = root.model.data(root.selectionModel.selectedIndexes[i], FeedsModel.FeeduidRole);
            }
            (Qt.createComponent("org.kde.kasts", "RemoveArchiveRestoreFeedsDialog").createObject(Controls.Overlay.overlay, {
                    feeduids: feeduids,
                    archived: root.model.archived
                }) as RemoveArchiveRestoreFeedsDialog).open();
        }
    }

    property Kirigami.Action feedDetailsAction: Kirigami.Action {
        icon.name: "documentinfo"
        text: KI18n.i18nc("@action:intoolbar Open view with more podcast details", "Podcast Details")
        visible: root.selectionModel.hasSelection && (root.selectionModel.selectedIndexes.length === 1)
        onTriggered: {
            const appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
            while (appPageStack.depth > (root.model.archived ? 2 : 1))
                appPageStack.pop();
            appPageStack.push(Qt.createComponent("org.kde.kasts", "FeedDetailsPage"), {
                feed: DataManager.getFeed(root.selectionModel.selectedIndexes[0].model.data(root.selectionModel.selectedIndexes[0], FeedsModel.FeeduidRole))
            });
        }
    }

    property Kirigami.Action selectModeAction: Kirigami.Action {
        icon.name: "edit-select"
        text: KI18n.i18nc("@action:intoolbar", "Enter Selection Mode")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: !root.selectionMode
        onTriggered: {
            root.selectionMode = true;
        }
    }

    readonly property list<Kirigami.Action> contextualActionList: [feedDetailsAction, archiveFeedAction, restoreFeedAction, deleteFeedAction, selectAllAction, selectNoneAction, selectModeAction]

    readonly property Component contextMenu: Component {
        id: contextMenu
        Addons.ConvergentContextMenu {
            actions: [root.feedDetailsAction, root.archiveFeedAction, root.restoreFeedAction, root.deleteFeedAction, root.selectModeAction]
        }
    }
}
