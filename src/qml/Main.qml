/**
 * SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
 * SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.config as KConfig
import org.kde.ki18n

import org.kde.kasts

import "Desktop"
import "Mobile"

Kirigami.ApplicationWindow {
    id: root

    title: KI18n.i18n("Kasts")

    // Account for SafeArea on android
    Binding {
        target: root.contentItem.anchors
        property: "rightMargin"
        value: root.SafeArea.margins.right
        when: root.globalDrawer ? root.globalDrawer.edge == Qt.LeftEdge : false
    }

    Binding {
        target: root.contentItem.anchors
        property: "leftMargin"
        value: root.SafeArea.margins.left
        when: root.globalDrawer ? root.globalDrawer.edge == Qt.RightEdge : false
    }

    width: Kirigami.Settings.isMobile ? Kirigami.Units.gridUnit * 20 : Kirigami.Units.gridUnit * 45
    height: Kirigami.Settings.isMobile ? Kirigami.Units.gridUnit * 37 : Kirigami.Units.gridUnit * 34

    // hide on startup when minimizeToTrayOnStartup has been set
    // avoid binding the visible property; otherwise the main window will
    // appear/disappear on toggling the setting
    visible: {
        visible = !(SettingsManager.showTrayIcon && SettingsManager.minimizeToTray && SettingsManager.minimizeToTrayOnStartup);
    }

    pageStack.clip: true
    pageStack.popHiddenPages: true
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.ShowBackButton

    // only have a single page visible at any time
    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn

    minimumWidth: Kirigami.Units.gridUnit * 17
    minimumHeight: Kirigami.Units.gridUnit * 12

    readonly property int isWidescreen: width > Kirigami.Units.gridUnit * 33
    readonly property int miniplayerSize: Kirigami.Units.gridUnit * 3 + Kirigami.Units.gridUnit / 6
    readonly property int bottomMessageSpacing: {
        if (Kirigami.Settings.isMobile) {
            return (AudioManager.entryuid > 0 ? ((footerLoader.item as FooterBar).contentY == 0 ? miniplayerSize : 0) : 0);
        } else {
            return 0;
        }
    }
    property int lastFeeduid: 0
    property string currentPage: ""
    property int feedSorting: KastsState.feedSorting

    function pushPage(page: string): void {
        if (page === "SettingsView") {
            settingsView.open();
        } else {
            let pageObject = Qt.createComponent("org.kde.kasts", page);
            if (!pageObject) {
                page = "FeedListPage";
                pageObject = Qt.createComponent("org.kde.kasts", page);
            }
            pageStack.clear();
            pageStack.layers.clear();
            pageStack.push(pageObject);
            currentPage = page;
        }
    }

    function openPodcast(newFeeduid: int): void {
        pushPage("FeedListPage");
        lastFeeduid = newFeeduid;
        pageStack.push(Qt.createComponent("org.kde.kasts", "FeedDetailsPage", Component.PreferSynchronous, pageStack.get(0)), {
            feed: DataManager.getFeed(newFeeduid)
        });
    }

    KConfig.WindowStateSaver {
        configGroupName: "MainWindow"
    }

    property var settingsView: SettingsView {
        window: root
    }

    Component.onCompleted: {
        currentPage = KastsState.lastOpenedPage;
        pageStack.initialPage = pushPage(currentPage);
    }

    Component.onDestruction: {
        KastsState.lastOpenedPage = currentPage;
        KastsState.feedSorting = feedSorting;
        KastsState.save();
    }

    property bool showGlobalDrawer: !Kirigami.Settings.isMobile || root.isWidescreen

    globalDrawer: globalDrawerLoader.item as KastsGlobalDrawer

    Loader {
        id: globalDrawerLoader
        active: root.showGlobalDrawer
        sourceComponent: KastsGlobalDrawer {}
    }

    // Implement slots for MPRIS2 signals
    Connections {
        target: AudioManager
        function onRaiseWindowRequested(): void {
            root.visible = true;
            root.show();
            root.raise();
            root.requestActivate();
        }
    }
    Connections {
        target: AudioManager
        function onQuitRequested(): void {
            root.close();
        }
    }

    header: Loader {
        id: headerLoader
        active: !Kirigami.Settings.isMobile
        visible: active
        anchors.left: Utils.qtAbove69 ? parent.left : undefined
        anchors.right: Utils.qtAbove69 ? parent.right : undefined

        sourceComponent: HeaderBar {
            focus: true
        }
    }

    // create space at the bottom to show miniplayer without it hiding stuff
    // underneath
    pageStack.anchors.bottomMargin: footerNotifications.height + ((AudioManager.entryuid > 0 && Kirigami.Settings.isMobile) ? miniplayerSize + 1 + (bottomToolbarLoader.active ? 0 : root.SafeArea.margins.bottom) : 0)

    Loader {
        id: footerLoader

        anchors.fill: parent
        active: AudioManager.entryuid > 0 && Kirigami.Settings.isMobile
        visible: active
        z: (!item || (item as Flickable).contentY === 0) ? -1 : 999
        sourceComponent: FooterBar {
            contentHeight: root.height * 2
            focus: true
            contentToPlayerSpacing: bottomToolbarLoader.active ? (bottomToolbarLoader.item as BottomToolbar).height + 1 : root.SafeArea.margins.bottom
        }
    }

    footer: Loader {
        id: bottomToolbarLoader
        visible: active
        height: visible ? implicitHeight : 0
        active: Kirigami.Settings.isMobile && !root.isWidescreen
        sourceComponent: BottomToolbar {
            visible: opacity > 0
            opacity: (!footerLoader.item || (footerLoader.item as Flickable).contentY === 0) ? 1 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: Kirigami.Units.shortDuration
                }
            }
        }
    }

    ColumnLayout {
        id: footerNotifications
        anchors {
            bottom: parent.bottom
            right: parent.right
            left: parent.left
            bottomMargin: root.bottomMessageSpacing
        }
        spacing: 0

        // This InlineMessage is used for displaying error messages
        ErrorNotification {
            id: _errorNotification
            Layout.fillWidth: true
        }

        // Notification that shows the progress of feed updates
        // It mimicks the behaviour of an InlineMessage, because InlineMessage does
        // not allow to add a BusyIndicator
        UpdateNotification {
            id: _updateNotification
            Layout.fillWidth: true
            text: KI18n.i18ncp("Number of Updated Podcasts", "Updated %2 of %1 Podcast", "Updated %2 of %1 Podcasts", Fetcher.updateTotal, Fetcher.updateProgress)
            showAbortButton: true

            function abortAction(): void {
                Fetcher.cancelFetching();
            }

            Connections {
                target: Fetcher
                function onUpdatingChanged(): void {
                    if (Fetcher.updating) {
                        _updateNotification.open();
                    } else {
                        _updateNotification.close();
                    }
                }
            }
        }

        // Notification to show progress of copying enclosure and images to new location
        UpdateNotification {
            id: moveStorageNotification
            Layout.fillWidth: true
            text: KI18n.i18ncp("Number of Moved Files", "Moved %2 of %1 File", "Moved %2 of %1 Files", StorageManager.storageMoveTotal, StorageManager.storageMoveProgress)
            showAbortButton: true

            function abortAction(): void {
                StorageManager.cancelStorageMove();
            }

            Connections {
                target: StorageManager
                function onStorageMoveStarted(): void {
                    moveStorageNotification.open();
                }
                function onStorageMoveFinished(): void {
                    moveStorageNotification.close();
                }
            }
        }

        // Notification that shows the progress of feed and episode syncing
        UpdateNotification {
            id: _updateSyncNotification
            Layout.fillWidth: true
            text: Sync.syncProgressText
            showAbortButton: true

            function abortAction(): void {
                Sync.abortSync();
            }

            Connections {
                target: Sync
                function onSyncProgressChanged(): void {
                    if (Sync.syncStatus != SyncUtils.NoSync && Sync.syncProgress === 0) {
                        _updateSyncNotification.open();
                    } else if (Sync.syncStatus === SyncUtils.NoSync) {
                        _updateSyncNotification.close();
                    }
                }
            }
        }
    }

    property UpdateNotification updateNotification: _updateNotification

    property UpdateNotification updateSyncNotification: _updateSyncNotification

    property ErrorNotification errorNotification: _errorNotification

    // overlay with log of all errors that have happened
    ErrorListOverlay {
        id: _errorListOverlay
    }
    property ErrorListOverlay errorOverlay: _errorListOverlay

    // Overlay with options what to do when metered downloads are not allowed
    property ConnectionCheckAction downloadOverlay: ConnectionCheckAction {
        headingText: KI18n.i18nc("@info:status", "Podcast downloads are currently not allowed on metered connections")
        condition: NetworkConnectionManager.episodeDownloadsAllowed
        property var entryuid: undefined
        property var selection: undefined

        function action(): void {
            if (selection) {
                DataManager.bulkDownloadEnclosuresByIndex(selection);
            } else if (entryuid) {
                DataManager.bulkDownloadEnclosures([entryuid]);
            }
            selection = undefined;
            entryuid = undefined;
        }

        function allowOnceAction(): void {
            SettingsManager.allowMeteredEpisodeDownloads = true;
            action();
            SettingsManager.allowMeteredEpisodeDownloads = false;
        }

        function alwaysAllowAction(): void {
            SettingsManager.allowMeteredEpisodeDownloads = true;
            SettingsManager.save();
            action();
        }
    }

    Connections {
        target: Sync
        function onPasswordInputRequired(): void {
            syncPasswordOverlay.open();
        }
    }

    SyncPasswordOverlay {
        id: syncPasswordOverlay
    }

    //Global Shortcuts
    Shortcut {
        sequence: "space"
        enabled: AudioManager.canPlay
        onActivated: AudioManager.playPause()
    }
    Shortcut {
        sequence: "n"
        enabled: AudioManager.canGoNext
        onActivated: AudioManager.next()
    }

    // Systray implementation
    Connections {
        target: root

        function onClosing(close: CloseEvent): void {
            if ((SystrayIcon.available && SettingsManager.showTrayIcon && SettingsManager.minimizeToTray) || Qt.platform.os == "android") {
                close.accepted = false;
                root.hide();
            } else {
                close.accepted = true;
                Qt.quit();
            }
        }
    }

    Connections {
        target: SystrayIcon

        function onRaiseWindow(): void {
            if (root.visible) {
                root.visible = false;
                root.hide();
            } else {
                root.visible = true;
                root.show();
                root.raise();
                root.requestActivate();
            }
        }
    }
}
