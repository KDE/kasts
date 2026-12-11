/**
 * SPDX-FileCopyrightText: 2021 Bart De Vries <bart@mogwai.be>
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

ListView {
    id: root
    clip: true
    property bool isQueue: false
    property bool enableActions: true
    readonly property bool enableSectionHeaders: root.model && (root.model.filterType == AbstractEpisodeProxyModel.NotDownloadedFilter || root.model.filterType === AbstractEpisodeProxyModel.DownloadedFilter)

    property EpisodeSelectionModel selectionModel: EpisodeSelectionModel {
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

    // Section headers; currently only shown when filtering for downloads
    section {
        delegate: Kirigami.ListSectionHeader {
            required property string section

            clip: true
            height: root.enableSectionHeaders ? implicitHeight : 0
            width: root.width
            visible: height > 0

            // NOTE: the DataTypes.EnclosureStatus enum values get converted to strings
            text: section ? (section == "Downloading" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Downloading") : section == "PartiallyDownloaded" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Incomplete Downloads") : section == "Downloaded" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Downloaded") : section == "Queued" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Queued") : section == "Downloadable" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Not Downloaded") : section == "NoEnclosure" ? KI18n.i18nc("@title:group Status of downloaded episodes", "Episodes without Media Files") : "") : ""
        }
        property: root.enableSectionHeaders ? "enclosureStatus" : ""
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
        case Qt.Key_Up:
            selectRelative(-1, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_Down:
            selectRelative(1, event.modifiers == Qt.ShiftModifier);
            return;
        case Qt.Key_PageUp:
            if (!atYBeginning) {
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
            if (!atYEnd) {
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
            if (!atYBeginning) {
                if (currentIndex > -1) {
                    selectRelative(-currentIndex, event.modifiers == Qt.ShiftModifier);
                    currentIndex = 0;
                }
                positionViewAtBeginning();
                event.accepted = true;
            }
            return;
        case Qt.Key_End:
            if (!atYEnd) {
                if (currentIndex > -1) {
                    selectRelative(count - 1 - currentIndex, event.modifiers == Qt.ShiftModifier);
                    currentIndex = count - 1;
                }
                positionViewAtEnd();
                event.accepted = true;
            }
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
        var nextRow = Math.min(Math.max((root.currentIndex) + delta, 0), root.count - 1);

        if (append) {
            root.selectionModel.addToSelection(nextRow, root.ongoingSelectionStartIndex, ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
        } else {
            if (!root.selectionMode) {
                root.selectionModel.select(root.model.index(nextRow, 0), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Rows);
            }
        }
    }

    // For lack of a better place, we put generic entry list actions here so
    // they can be re-used across the different ListViews.
    Component {
        id: sortMenuComponent
        Addons.ConvergentContextMenu {
            id: sortMenu
            property Controls.ActionGroup sortGroup: Controls.ActionGroup {}

            property Instantiator repeater: Instantiator {
                model: ListModel {
                    id: sortModel
                    // have to use script because KI18n.i18n doesn't work within ListElement
                    Component.onCompleted: {
                        const sortList = [AbstractEpisodeProxyModel.DateDescending, AbstractEpisodeProxyModel.DateAscending];
                        for (let i in sortList) {
                            sortModel.append({
                                "name": root.model.getSortName(sortList[i]),
                                "iconName": root.model.getSortIconName(sortList[i]),
                                "sortType": sortList[i]
                            });
                        }
                    }
                }

                Kirigami.Action {
                    required property string iconName
                    required property string name
                    required property int sortType

                    icon.name: iconName
                    text: name
                    checkable: !root.isQueue
                    checked: !root.isQueue && (root.model.sortType === sortType)
                    Controls.ActionGroup.group: root.isQueue ? null : sortMenu.sortGroup

                    onTriggered: {
                        if (root.isQueue) {
                            QueueModel.sortQueue(sortType);
                        } else {
                            root.model.sortType = sortType;
                        }
                    }
                }

                onObjectAdded: (index, object) => {
                    sortMenu.actions.push(object);
                }
            }
        }
    }

    readonly property Kirigami.Action sortAction: Kirigami.Action {
        id: sortActionRoot
        icon.name: "view-sort"
        text: KI18n.i18nc("@action:intoolbar Open menu with options to sort episodes", "Sort")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        tooltip: KI18n.i18nc("@info:tooltip", "Select how to sort episodes")
        onTriggered: {
            const item = sortMenuComponent.createObject(root.Controls.Overlay.overlay);
            (item as Addons.ConvergentContextMenu).popup();
        }
    }

    Component {
        id: filterMenuComponent
        Addons.ConvergentContextMenu {
            id: filterMenu
            property Controls.ActionGroup filterGroup: Controls.ActionGroup {}

            property Instantiator repeater: Instantiator {
                model: ListModel {
                    id: filterModel
                    // have to use script because KI18n.i18n doesn't work within ListElement
                    Component.onCompleted: {
                        const filterList = [AbstractEpisodeProxyModel.NoFilter, AbstractEpisodeProxyModel.ReadFilter, AbstractEpisodeProxyModel.NotReadFilter, AbstractEpisodeProxyModel.NewFilter, AbstractEpisodeProxyModel.NotNewFilter, AbstractEpisodeProxyModel.FavoriteFilter, AbstractEpisodeProxyModel.NotFavoriteFilter, AbstractEpisodeProxyModel.DownloadedFilter, AbstractEpisodeProxyModel.NotDownloadedFilter];
                        for (let i in filterList) {
                            filterModel.append({
                                name: root.model.getFilterName(filterList[i]),
                                filterType: filterList[i]
                            });
                        }
                    }
                }

                Kirigami.Action {
                    required property string name
                    required property int filterType

                    text: name
                    checkable: true
                    checked: root.model.filterType === filterType
                    Controls.ActionGroup.group: filterMenu.filterGroup

                    onTriggered: {
                        root.model.filterType = filterType;
                    }
                }

                onObjectAdded: (index, object) => {
                    filterMenu.actions.push(object);
                }
            }
        }
    }

    readonly property Kirigami.Action filterAction: Kirigami.Action {
        id: filterActionRoot
        visible: root.enableActions && !root.isQueue
        enabled: visible
        icon.name: "view-filter"
        text: KI18n.i18nc("@action:intoolbar Button to open menu to filter episodes based on their status (played, new, etc.)", "Filter")
        tooltip: KI18n.i18nc("@info:tooltip", "Filter episodes by status")
        onTriggered: {
            const item = filterMenuComponent.createObject(root.Controls.Overlay.overlay);
            (item as Addons.ConvergentContextMenu).popup();
        }
    }

    readonly property Kirigami.Action selectAllAction: Kirigami.Action {
        icon.name: "edit-select-all"
        text: KI18n.i18n("Select All")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: true
        onTriggered: {
            root.selectionModel.select(root.model.index(0, 0), ItemSelectionModel.ClearAndSelect | ItemSelectionModel.Columns);
        }
    }

    readonly property Kirigami.Action selectNoneAction: Kirigami.Action {
        icon.name: "edit-select-none"
        text: KI18n.i18n("Deselect All")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: root.selectionModel.hasSelection
        onTriggered: {
            root.selectionModel.clearSelection();
        }
    }

    readonly property Kirigami.Action addToQueueAction: Kirigami.Action {
        text: KI18n.i18n("Add to Queue")
        icon.name: "media-playlist-append"
        visible: root.enableActions && root.selectionModel.hasNotQueued
        onTriggered: {
            DataManager.bulkQueueStatusByIndex(true, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action removeFromQueueAction: Kirigami.Action {
        text: KI18n.i18n("Remove from Queue")
        icon.name: "list-remove"
        visible: root.enableActions && root.selectionModel.hasQueued
        onTriggered: {
            DataManager.bulkQueueStatusByIndex(false, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markPlayedAction: Kirigami.Action {
        text: KI18n.i18n("Mark as Played")
        visible: root.enableActions && root.selectionModel.hasNotPlayed
        onTriggered: {
            DataManager.bulkMarkReadByIndex(true, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markNotPlayedAction: Kirigami.Action {
        text: KI18n.i18n("Mark as Unplayed")
        visible: root.enableActions && root.selectionModel.hasPlayed
        onTriggered: {
            DataManager.bulkMarkReadByIndex(false, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markNewAction: Kirigami.Action {
        text: KI18n.i18n("Label as \"New\"")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: root.enableActions && root.selectionModel.hasNotNew
        onTriggered: {
            DataManager.bulkMarkNewByIndex(true, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markNotNewAction: Kirigami.Action {
        text: KI18n.i18n("Remove \"New\" Label")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: root.enableActions && root.selectionModel.hasNew
        onTriggered: {
            DataManager.bulkMarkNewByIndex(false, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markFavoriteAction: Kirigami.Action {
        text: KI18n.i18nc("@action:intoolbar Button to add a podcast episode as favorite", "Add to Favorites")
        icon.name: "starred-symbolic"
        visible: root.enableActions && root.selectionModel.hasNotFavorite
        onTriggered: {
            DataManager.bulkMarkFavoriteByIndex(true, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action markNotFavoriteAction: Kirigami.Action {
        text: KI18n.i18nc("@action:intoolbar Button to remove the \"favorite\" property of a podcast episode", "Remove from Favorites")
        icon.name: "non-starred-symbolic"
        visible: root.enableActions && root.selectionModel.hasFavorite
        onTriggered: {
            DataManager.bulkMarkFavoriteByIndex(false, root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action downloadEnclosureAction: Kirigami.Action {
        text: KI18n.i18n("Download")
        icon.name: "download"
        visible: root.enableActions && root.selectionModel.hasNotDownloaded
        onTriggered: {
            (root.Controls.ApplicationWindow.window as Main).downloadOverlay.selection = root.selectionModel.selectedIndexes;
            (root.Controls.ApplicationWindow.window as Main).downloadOverlay.run();
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action deleteEnclosureAction: Kirigami.Action {
        text: KI18n.i18ncp("context menu action", "Delete Download", "Delete Downloads", root.selectionModel.selectedIndexes.length)
        icon.name: "delete"
        visible: root.enableActions && root.selectionModel.hasDownloaded
        onTriggered: {
            DataManager.bulkDeleteEnclosuresByIndex(root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action cancelDownloadAction: Kirigami.Action {
        text: KI18n.i18ncp("context menu action", "Cancel Download", "Cancel Downloads", root.selectionModel.selectedIndexes.length)
        icon.name: "process-stop"
        visible: root.enableActions && root.selectionModel.hasDownloading
        onTriggered: {
            DataManager.bulkCancelDownloadEnclosuresByIndex(root.selectionModel.selectedIndexes);
            root.selectionModel.updateSelectionStatus();
        }
    }

    readonly property Kirigami.Action streamAction: Kirigami.Action {
        text: KI18n.i18nc("@action:inmenu Action to start playback by streaming the episode rather than downloading it first", "Stream")
        icon.name: "media-playback-cloud"
        visible: root.enableActions && root.selectionModel.selectedIndexes.length === 1
        onTriggered: {
            if (!root.selectionModel.selectedIndexes[0].data(AbstractEpisodeModel.QueueStatusRole)) {
                DataManager.bulkQueueStatus(true, [root.selectionModel.selectedIndexes[0].data(AbstractEpisodeModel.EntryuidRole)]);
            }
            AudioManager.entryuid = root.selectionModel.selectedIndexes[0].data(AbstractEpisodeModel.EntryuidRole);
            AudioManager.play();
        }
    }

    property Kirigami.Action selectModeAction: Kirigami.Action {
        icon.name: "edit-select"
        text: KI18n.i18nc("@action:intoolbar", "Enter Selection Mode")
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: root.enableActions && !root.selectionMode
        onTriggered: {
            root.selectionMode = true;
        }
    }

    readonly property list<Kirigami.Action> defaultActionList: [sortAction, filterAction, addToQueueAction, removeFromQueueAction, markPlayedAction, markNotPlayedAction, markNewAction, markNotNewAction, markFavoriteAction, markNotFavoriteAction, downloadEnclosureAction, cancelDownloadAction, deleteEnclosureAction, streamAction, selectAllAction, selectNoneAction, selectModeAction]

    readonly property Component contextMenu: Component {
        id: contextMenu
        Addons.ConvergentContextMenu {
            actions: [root.addToQueueAction, root.removeFromQueueAction, root.markPlayedAction, root.markNotPlayedAction, root.markNewAction, root.markNotNewAction, root.markFavoriteAction, root.markNotFavoriteAction, root.downloadEnclosureAction, root.cancelDownloadAction, root.deleteEnclosureAction, root.streamAction, root.selectModeAction]
        }
    }
}
