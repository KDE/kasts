/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import Qt.labs.platform
import QtQml.Models

import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Addons
import org.kde.ki18n

import org.kde.kasts

Kirigami.ScrollablePage {
    id: root

    property bool archived: false // show archived podcasts?

    title: archived ? KI18n.i18nc("@title of page with list of archived podcast subscriptions", "Archived Podcasts") : KI18n.i18nc("@title of page with list of podcast subscriptions", "Subscriptions")

    LayoutMirroring.enabled: Application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    anchors.margins: 0
    padding: 0

    supportsRefreshing: !archived
    onRefreshingChanged: {
        if (refreshing) {
            updateAllFeeds.run();
            refreshing = false;
        }
    }

    Component.onDestruction: {
        if (!archived) {
            KastsState.feedSorting = gridView.model.sortType;
            KastsState.feedCountProperty = gridView.model.countProperty;
            KastsState.save();
        }
    }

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
                        const sortList = [FeedsProxyModel.NameAscending, FeedsProxyModel.NameDescending, FeedsProxyModel.UnreadDescending, FeedsProxyModel.UnreadAscending, FeedsProxyModel.NewDescending, FeedsProxyModel.NewAscending, FeedsProxyModel.FavoriteDescending, FeedsProxyModel.FavoriteAscending];
                        for (let i in sortList) {
                            sortModel.append({
                                name: gridView.model.getSortName(sortList[i]),
                                iconName: gridView.model.getSortIconName(sortList[i]),
                                sortType: sortList[i]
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
                    checkable: true
                    checked: gridView.model.sortType === sortType
                    Controls.ActionGroup.group: sortMenu.sortGroup

                    onTriggered: {
                        gridView.model.sortType = sortType;
                    }
                }

                onObjectAdded: (index, object) => {
                    sortMenu.actions.push(object);
                }
            }
        }
    }

    Component {
        id: countMenuComponent
        Addons.ConvergentContextMenu {
            id: countMenu

            property Controls.ActionGroup countGroup: Controls.ActionGroup {}

            property Instantiator repeater: Instantiator {
                model: ListModel {
                    id: countModel
                    // have to use script because KI18n.i18n doesn't work within ListElement
                    Component.onCompleted: {
                        const countList = [FeedsProxyModel.CountType.Auto, FeedsProxyModel.CountType.Unread, FeedsProxyModel.CountType.New, FeedsProxyModel.CountType.Favorite, FeedsProxyModel.CountType.None];
                        for (let i in countList) {
                            countModel.append({
                                name: gridView.model.getCountName(countList[i]),
                                countProperty: countList[i]
                            });
                        }
                    }
                }

                Kirigami.Action {
                    required property string name
                    required property int countProperty

                    text: name
                    checkable: true
                    checked: gridView.model.countProperty === countProperty
                    Controls.ActionGroup.group: countMenu.countGroup

                    onTriggered: {
                        gridView.model.countProperty = countProperty;
                    }
                }

                onObjectAdded: (index, object) => {
                    countMenu.actions.push(object);
                }
            }
        }
    }

    property list<Kirigami.Action> pageActions: [
        Kirigami.Action {
            visible: Kirigami.Settings.isMobile
            text: KI18n.i18nc("@title of page allowing to search for new podcasts online", "Discover")
            icon.name: "search"
            onTriggered: {
                ((root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack as Kirigami.PageRow).push(Qt.createComponent("org.kde.kasts", "DiscoverPage"));
            }
        },
        Kirigami.Action {
            visible: !root.archived
            text: KI18n.i18nc("@action:intoolbar", "Refresh All Podcasts")
            icon.name: "view-refresh"
            onTriggered: root.refreshing = true
        },
        Kirigami.Action {
            id: pageAddAction
            visible: !root.archived
            text: KI18n.i18nc("@action:intoolbar", "Add Podcast…")
            icon.name: "list-add"
            onTriggered: {
                addSheet.open();
            }
        },
        Kirigami.Action {
            visible: !root.archived
            text: KI18n.i18nc("@action:intoolbar", "Archived podcasts")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: {
                var appPageStack = (root.Controls.ApplicationWindow.window as Kirigami.ApplicationWindow).pageStack;
                appPageStack.push(Qt.createComponent("org.kde.kasts", "FeedListPage"), {
                    archived: true
                });
            }
        },
        Kirigami.Action {
            id: sortActionRoot
            icon.name: "view-sort"
            text: KI18n.i18nc("@action:intoolbar Open menu with options to sort subscriptions", "Sort")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            tooltip: KI18n.i18nc("@info:tooltip", "Select how to sort subscriptions")
            onTriggered: {
                const item = sortMenuComponent.createObject(root.Controls.Overlay.overlay);
                (item as Addons.ConvergentContextMenu).popup();
            }
        },
        Kirigami.Action {
            id: countActionRoot
            visible: !root.archived
            text: KI18n.i18nc("@action:intoolbar Open menu with options to select what to count on podcast items (e.g. number of unplayed episodes)", "Counter")
            displayHint: Kirigami.DisplayHint.AlwaysHide
            tooltip: KI18n.i18nc("@info:tooltip", "Select which number to display in counter")
            onTriggered: {
                const item = countMenuComponent.createObject(root.Controls.Overlay.overlay);
                (item as Addons.ConvergentContextMenu).popup();
            }
        },
        Kirigami.Action {
            id: searchActionButton
            icon.name: "search"
            text: KI18n.i18nc("@action:intoolbar", "Search")
            checkable: true
        },
        Kirigami.Action {
            id: pageImportAction
            visible: !root.archived
            text: KI18n.i18nc("@action:intoolbar", "Import Podcasts…")
            icon.name: "document-import"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: importDialog.open()
        },
        Kirigami.Action {
            text: KI18n.i18nc("@action:intoolbar", "Export Podcasts…")
            visible: !root.archived
            icon.name: "document-export"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: exportDialog.open()
        }
    ]

    // add the default actions through onCompleted to add them to the ones
    // defined above
    Component.onCompleted: {
        for (let i in gridView.contextualActionList) {
            pageActions.push(gridView.contextualActionList[i]);
        }
    }

    actions: pageActions

    header: ColumnLayout {
        spacing: 0

        Loader {
            Layout.fillWidth: true

            active: searchActionButton.checked
            visible: active
            sourceComponent: SearchBar {
                proxyModel: gridView.model
                parentKey: searchActionButton
                showSearchFilters: false
                placeholderText: KI18n.i18nc("@label:textbox Placeholder text for search field", "Search subscriptions…")
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            position: Kirigami.InlineMessage.Header
            type: Kirigami.MessageType.Positive
            visible: gridView.selectionMode === true
            text: KI18n.i18nc("@info:status", "Selection Mode: Click on items to select or deselect them.")

            actions: [
                Kirigami.Action {
                    icon.name: "dialog-close"
                    text: KI18n.i18nc("@action:button to exit selection mode", "Exit")
                    onTriggered: gridView.selectionMode = false
                }
            ]
        }
    }

    AddFeedSheet {
        id: addSheet
    }

    FileDialog {
        id: importDialog
        title: KI18n.i18nc("@title:window", "Import Podcasts")
        folder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
        nameFilters: [KI18n.i18nc("@label:listbox File filter option in file dialog", "OPML Files (*.opml)"), KI18n.i18nc("@label:listbox File filter option in file dialog", "XML Files (*.xml)"), KI18n.i18nc("@label:listbox File filter option in file dialog", "All Files (*)")]
        onAccepted: DataManager.importFeeds(file)
    }

    FileDialog {
        id: exportDialog
        title: KI18n.i18nc("@title:window", "Export Podcasts")
        folder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
        nameFilters: [KI18n.i18nc("@label:listbox File filter option in file dialog", "OPML Files (*.opml)"), KI18n.i18nc("@label:listbox File filter option in file dialog", "All Files (*)")]
        onAccepted: DataManager.exportFeeds(file)
        fileMode: FileDialog.SaveFile
    }

    ConnectionCheckAction {
        id: updateAllFeeds
    }

    FeedListGridView {
        id: gridView

        model: FeedsProxyModel {
            archived: root.archived // show archived podcasts?
            sortType: KastsState.feedSorting
            property int countProperty: KastsState.feedCountProperty
        }

        Kirigami.PlaceholderMessage {
            id: placeholderMessage
            visible: gridView.count === 0 && !root.archived
            width: Kirigami.Units.gridUnit * 20
            anchors.centerIn: parent
            type: gridView.model.searchFilter === "" ? Kirigami.PlaceholderMessage.Actionable : Kirigami.PlaceholderMessage.Informational
            text: gridView.model.searchFilter === "" ? KI18n.i18nc("@info Placeholder message for empty podcast list", "No podcasts added yet") : KI18n.i18nc("@info Placeholder message for podcast list when no podcast matches the search criteria", "No podcasts found")
            explanation: gridView.model.searchFilter === "" ? KI18n.i18nc("@info:tipoftheday", "Get started by adding podcasts:") : ""

            readonly property int buttonSize: Math.max(discoverButton.implicitWidth, addButton.implicitWidth, importButton.implicitWidth, syncButton.implicitWidth)

            ColumnLayout {
                Layout.alignment: Qt.AlignHCenter

                // These actions are also in the toolbar, but duplicating some here
                // to give them more descriptive names
                Controls.Button {
                    id: discoverButton
                    visible: gridView.model.searchFilter === ""
                    Layout.preferredWidth: placeholderMessage.buttonSize
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Kirigami.Units.gridUnit
                    action: Kirigami.Action {
                        icon.name: "search"
                        text: KI18n.i18nc("@action:button", "Search Online")
                        onTriggered: (root.Controls.ApplicationWindow.window as Main).pushPage("DiscoverPage")
                    }
                }

                Controls.Button {
                    id: addButton
                    visible: gridView.model.searchFilter === ""
                    Layout.preferredWidth: placeholderMessage.buttonSize
                    Layout.alignment: Qt.AlignHCenter
                    action: pageAddAction
                }

                Controls.Button {
                    id: importButton
                    visible: gridView.model.searchFilter === ""
                    Layout.preferredWidth: placeholderMessage.buttonSize
                    Layout.alignment: Qt.AlignHCenter
                    action: pageImportAction
                }

                Controls.Button {
                    id: syncButton
                    visible: gridView.model.searchFilter === ""
                    Layout.preferredWidth: placeholderMessage.buttonSize
                    Layout.alignment: Qt.AlignHCenter
                    action: Kirigami.Action {
                        text: KI18n.i18nc("@action:button", "Synchronize")
                        icon.name: "state-sync"
                        onTriggered: {
                            // not using pushPage here in order to open the sync page directly
                            (root.Controls.ApplicationWindow.window as Main).settingsView.open("Synchronization");
                        }
                    }
                }
            }
        }
    }
}
