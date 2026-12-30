// SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
// SPDX-FileCopyrightText: 2021-2022 Bart De Vries <bart@mogwai.be>
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.ki18n

import org.kde.kasts

Kirigami.OverlayDrawer {
    id: root
    modal: false
    closePolicy: Controls.Popup.NoAutoClose
    edge: Application.layoutDirection === Qt.RightToLeft ? Qt.RightEdge : Qt.LeftEdge

    readonly property Main main: root.Controls.ApplicationWindow.window as Main
    readonly property real pinnedWidth: Kirigami.Units.gridUnit * 3
    readonly property real widescreenBigWidth: Kirigami.Units.gridUnit * 10
    readonly property int isWidescreen: root.main.isWidescreen
    readonly property int buttonDisplayMode: isWidescreen && !Kirigami.Settings.isMobile ? Kirigami.NavigationTabButton.TextBesideIcon : Kirigami.NavigationTabButton.IconOnly

    width: leftPadding + rightPadding + ((Controls.ApplicationWindow.window as Main).showGlobalDrawer ? (isWidescreen && !Kirigami.Settings.isMobile ? widescreenBigWidth : pinnedWidth) : 0)

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    leftPadding: edge === Qt.LeftEdge ? SafeArea.margins.left : 0
    rightPadding: edge === Qt.RightEdge ? SafeArea.margins.right : 0
    topPadding: 0 // top SafeArea margin is applied to the searchbar to make colours match
    bottomPadding: SafeArea.margins.bottom

    contentItem: Loader {
        id: sidebarColumn
        active: root.main.showGlobalDrawer

        sourceComponent: ColumnLayout {
            spacing: 0

            Controls.ToolBar {
                Layout.fillWidth: true
                Layout.preferredHeight: root.main.pageStack.globalToolBar.preferredHeight

                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                topPadding: Kirigami.Units.smallSpacing + SafeArea.margins.top
                bottomPadding: Kirigami.Units.smallSpacing

                contentItem: GlobalSearchField {}
            }

            Controls.ScrollView {
                id: scrollView
                Layout.fillWidth: true
                Layout.fillHeight: true

                Controls.ScrollBar.vertical.policy: Controls.ScrollBar.AlwaysOff
                Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
                contentWidth: -1 // disable horizontal scroll

                ColumnLayout {
                    id: column
                    width: scrollView.width
                    spacing: 0

                    Kirigami.NavigationTabButton {
                        Layout.fillWidth: true
                        display: root.buttonDisplayMode
                        action: root.main.queuePageAction
                    }

                    Kirigami.NavigationTabButton {
                        Layout.fillWidth: true
                        display: root.buttonDisplayMode
                        action: root.main.feedListPageAction
                    }

                    Kirigami.NavigationTabButton {
                        Layout.fillWidth: true
                        display: root.buttonDisplayMode
                        action: root.main.episodeListPageAction
                    }

                    Kirigami.NavigationTabButton {
                        Layout.fillWidth: true
                        display: root.buttonDisplayMode
                        action: root.main.addFeedPageAction
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillWidth: true
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.leftMargin: Kirigami.Units.smallSpacing
            }

            Kirigami.NavigationTabButton {
                Layout.fillWidth: true
                display: root.buttonDisplayMode
                action: root.main.settingsPageAction
            }
        }
    }
}
