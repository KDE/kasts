/**
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls

import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.kirigamiaddons.components as Addons
import org.kde.ki18n

import org.kde.kasts

FormCard.FormCardPage {
    id: root

    title: KI18n.i18nc("@title of page to add new podcasts", "Add Podcasts")

    readonly property list<AbstractPodcastSearchModel> searchModels: [
        PodcastIndexSearchModel {},
        ItunesSearchModel {}
    ]

    property AbstractPodcastSearchModel podcastSearchModel: searchModels[0]

    readonly property Component searchProviderMenuComponent: Component {
        Addons.ConvergentContextMenu {
            id: searchProviderMenu

            // property Controls.ActionGroup searchProviderGroup: Controls.ActionGroup {}

            readonly property Instantiator instantiator: Instantiator {
                model: root.searchModels

                delegate: Kirigami.Action {
                    required property AbstractPodcastSearchModel modelData

                    text: modelData.name
                    checkable: true
                    autoExclusive: true
                    checked: modelData.name == root.podcastSearchModel.name
                    onTriggered: {
                        root.podcastSearchModel = Qt.binding(() => {
                            return modelData;
                        });
                    }
                }

                onObjectAdded: (index, object) => {
                    searchProviderMenu.actions.push(object as Kirigami.Action);
                }
            }
        }
    }

    FormCard.FormHeader {
        title: KI18n.i18nc("@title Form header for podcast internet search", "Search Online")
        Layout.fillWidth: true
    }

    FormCard.FormCard {
        Layout.fillWidth: true

        FormCard.AbstractFormDelegate {
            background: null
            Accessible.role: Accessible.EditableText

            contentItem: Kirigami.SearchField {
                id: textField
                Layout.fillWidth: true
                placeholderText: root.podcastSearchModel.placeholderText
                focus: true
                autoAccept: false
                onAccepted: {
                    if (textField.text !== "") {
                        (Controls.ApplicationWindow.window as Main).pageStack.push(Qt.createComponent("org.kde.kasts", "DiscoverPage"), {
                            searchModels: root.searchModels,
                            podcastSearchModel: root.podcastSearchModel,
                            searchProviderMenuComponent: root.searchProviderMenuComponent,
                            searchText: textField.text
                        });
                        root.podcastSearchModel.search(textField.text);
                    }
                }

                Kirigami.Action {
                    id: searchSettingsButton
                    icon.name: "settings-configure"
                    text: KI18n.i18nc("@action:intoolbar", "Select Search Provider")

                    onTriggered: {
                        const item = root.searchProviderMenuComponent.createObject(root.Controls.Overlay.overlay);
                        (item as Addons.ConvergentContextMenu).popup();
                    }
                }

                Component.onCompleted: {
                    var origAction = rightActions[0];
                    rightActions[0] = searchSettingsButton;
                    rightActions.push(origAction);
                }
            }
        }
    }
}
