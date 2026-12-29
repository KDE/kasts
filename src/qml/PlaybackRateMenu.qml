/**
 * SPDX-FileCopyrightText: 2023 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls

import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Addons

import org.kde.ki18n

import org.kde.kasts

Addons.ConvergentContextMenu {
    id: root

    headerContentItem: Kirigami.Heading {
        level: 2
        text: KI18n.i18nc("@title:window", "Select Playback Rate")
    }

    function resetModel(): void {
        actions = [];
        playbackRateModel.clear();
        for (let rate in SettingsManager.playbackRates) {
            playbackRateModel.append({
                value: (SettingsManager.playbackRates[rate] / 100.0).toFixed(2),
                name: (SettingsManager.playbackRates[rate] / 100.0).toFixed(2) + "x"
            });
        }
        actions.push(separator);
        actions.push(customizeAction);
        actions.push(separator);
        actions.push(skipSilenceAction);
    }

    // Using instantiator because using Repeater made the separator show up in
    // the wrong place
    readonly property Instantiator instantiator: Instantiator {
        model: root.playbackRateModel

        delegate: Kirigami.Action {
            required property string value
            text: value
            checkable: true
            checked: value === AudioManager.playbackRate.toFixed(2)
            autoExclusive: true

            onTriggered: {
                if (checked) {
                    AudioManager.playbackRate = value;
                }
                root.close();
            }
        }

        onObjectAdded: (index, object) => root.actions.push(object)
    }

    readonly property Kirigami.Action separator: Kirigami.Action {
        separator: true
    }

    readonly property Kirigami.Action customizeAction: Kirigami.Action {
        text: KI18n.i18nc("@action:button", "Customize")
        icon.name: "settings-configure"
        onTriggered: (root.customizeDialog.createObject(parent) as PlaybackRateCustomizerDialog).open()
    }

    readonly property Kirigami.Action skipSilenceAction: Kirigami.Action {
        text: KI18n.i18nc("@action:button", "Skip Silence")
        checkable: true
        checked: AudioManager.canSkipSilence ? AudioManager.skipSilence : false
        enabled: AudioManager.canSkipSilence
        onTriggered: {
            AudioManager.skipSilence = checked;
        }
    }

    readonly property ListModel playbackRateModel: ListModel {
        Component.onCompleted: {
            root.resetModel();
        }
    }

    readonly property Component customizeDialog: Component {
        PlaybackRateCustomizerDialog {
            onAccepted: {
                var newRates = getRateList();
                SettingsManager.playbackRates = newRates;
                SettingsManager.save();
                root.resetModel();
            }
        }
    }
}
