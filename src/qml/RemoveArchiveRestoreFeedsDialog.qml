/**
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls

import org.kde.kirigami as Kirigami
import org.kde.ki18n

import org.kde.kasts

Kirigami.PromptDialog {
    id: root

    required property list<int> feeduids
    required property bool archived // are the feeds already in the archive?

    maximumWidth: Kirigami.Units.gridUnit * 25

    standardButtons: Kirigami.Dialog.NoButton
    showCloseButton: true

    function closePages() {
        const pageStack = (root.Controls.ApplicationWindow.window as Main).pageStack;
        while (pageStack.depth > (archived ? 2 : 1)) {
            if (pageStack.lastItem instanceof FeedDetailsPage) {
                for (const feeduid of root.feeduids) {
                    if ((pageStack.lastItem as FeedDetailsPage).feed?.feeduid === feeduid) {
                        // We've arrived at this page and popped it, so we stop popping
                        pageStack.pop();
                        return;
                    }
                }
            }
            if (pageStack.lastItem instanceof FeedListPage || pageStack.lastItem instanceof DiscoverPage) {
                return;
            }
            pageStack.pop();
        }
    }

    title: KI18n.i18ncp("@title of dialog for deleting or archiving podcasts", "Remove / Archive Podcast", "Remove / Archive Podcasts", root.feeduids.length)

    ColumnLayout {
        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: KI18n.i18nc("@info inside dialog box", "Delete will completely remove all episodes, downloads, history and statistics related to the podcast.")
        }

        Kirigami.SelectableLabel {
            visible: !root.archived
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: KI18n.i18nc("@info inside dialog box", "Archive will hide the podcast and its episodes from the main lists and will stop retrieving updates. Existing downloads, play statuses and statistics will be kept.")
        }
    }

    customFooterActions: [
        Kirigami.Action {
            icon.name: "delete"
            text: KI18n.i18ncp("@action:button on a dialog box", "Remove Podcast", "Remove Podcasts", root.feeduids.length)
            onTriggered: {
                root.closePages();
                DataManager.removeFeeds(root.feeduids);
                root.close();
            }
        },
        Kirigami.Action {
            visible: !root.archived
            icon.name: "archive-insert"
            text: KI18n.i18ncp("@action:button on a dialog box", "Archive Podcast", "Archive Podcasts", root.feeduids.length)
            onTriggered: {
                root.closePages();
                DataManager.archiveFeeds(root.feeduids);
                root.close();
            }
        },
        Kirigami.Action {
            visible: root.archived
            icon.name: "archive-extract"
            text: KI18n.i18ncp("@action:button on a dialog box", "Restore Podcast", "Restore Podcasts", root.feeduids.length)
            onTriggered: {
                root.closePages();
                DataManager.unarchiveFeeds(root.feeduids);
                root.close();
            }
        }
    ]
}
