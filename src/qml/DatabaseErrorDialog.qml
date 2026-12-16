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
import org.kde.ki18n

import org.kde.kasts

Kirigami.PromptDialog {
    id: root

    maximumWidth: Kirigami.Units.gridUnit * 35

    dialogType: Kirigami.PromptDialog.Error
    standardButtons: Kirigami.Dialog.NoButton
    closePolicy: Kirigami.Dialog.NoAutoClose

    title: KI18n.i18nc("@title of dialog box", "Critical Database Error")

    ColumnLayout {

        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: KI18n.i18nc("@info inside a Critical Database Error dialog", "The most likely reason is a database version mismatch caused by downgrading the app to an earlier version.\nContinuing will likely lead to (further) database corruption.")
        }

        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: KI18n.i18nc("@info Text in a database error dialog. Abort refers to the standard 'abort' button on the dialog which should be translated the same as the button.", "'Abort' will close the app.")
        }

        Kirigami.SelectableLabel {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            visible: Database.availableBackups.length > 0
            text: KI18n.i18nc("@info Text in a database error dialog. Restore refers to the 'restore' button on this dialog and should be translated the same as the button.", "'Restore' will try to roll back to a saved copy from before the previous database upgrade. This will erase any changes made since that backup was made.")
        }
    }

    customFooterActions: [
        Kirigami.Action {
            text: KI18n.i18nc("@action:button on database error dialog", "Abort")
            icon.name: "dialog-cancel"
            onTriggered: {
                Qt.quit();
            }
        },
        Kirigami.Action {
            text: KI18n.i18nc("@action:button on database error dialog", "Restore DB backup")
            icon.name: "edit-undo-symbolic"
            visible: Database.availableBackups.length > 0
            onTriggered: {
                (restoreDialogComponent.createObject(Controls.Overlay.overlay) as Kirigami.MenuDialog).open();
            }
        },
        Kirigami.Action {
            text: KI18n.i18nc("@action:button on database error dialog", "Continue anyway")
            icon.name: "dialog-warning"
            onTriggered: {
                // ask confirmation again
                (confirmationDialogComponent.createObject(Controls.Overlay.overlay) as Kirigami.PromptDialog).open();
            }
        }
    ]

    Component {
        id: confirmationDialogComponent

        Kirigami.PromptDialog {
            standardButtons: Kirigami.Dialog.Cancel | Kirigami.Dialog.Ok
            closePolicy: Kirigami.Dialog.NoAutoClose
            dialogType: Kirigami.PromptDialog.Warning

            title: KI18n.i18nc("@title of dialog box", "Are you sure you want to continue?")
            subtitle: KI18n.i18nc("@info", "This will likely cause database corruption.")

            onAccepted: {
                close();
                root.close();
            }
        }
    }

    Component {
        id: restoreDialogComponent

        Kirigami.MenuDialog {
            id: restoreDialog
            closePolicy: Kirigami.Dialog.NoAutoClose

            title: KI18n.i18nc("@title of dialog box", "Select a database backup to restore")

            contentHeader: ColumnLayout {
                width: restoreDialog.width

                Kirigami.SelectableLabel {
                    Layout.fillWidth: true
                    padding: Kirigami.Units.largeSpacing
                    text: KI18n.i18nc("@info in a dialog box regarding picking a database backup to restore", "The backups are sorted from newest to oldest.")
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                }
            }

            contentHeaderControl.width: restoreDialog.width

            Instantiator {
                model: Database.availableBackups
                delegate: Kirigami.Action {
                    required property string modelData
                    icon.name: "database-symbolic"
                    text: modelData
                    onTriggered: {
                        if (Database.revertToBackup(modelData)) {
                            (restoreSucceededDialogComponent.createObject(Controls.Overlay.overlay) as Kirigami.PromptDialog).open();
                        } else {
                            (restoreFailedDialogComponent.createObject(Controls.Overlay.overlay) as Kirigami.PromptDialog).open();
                            restoreDialog.close();
                        }
                    }
                }

                onObjectAdded: (index, object) => {
                    restoreDialog.actions.push(object);
                }
            }
        }
    }

    Component {
        id: restoreSucceededDialogComponent

        Kirigami.PromptDialog {
            standardButtons: Kirigami.Dialog.Ok
            closePolicy: Kirigami.Dialog.NoAutoClose
            dialogType: Kirigami.PromptDialog.Success

            title: KI18n.i18nc("@title of dialog box", "Restoring backup database succeeded")
            subtitle: KI18n.i18nc("@info", "Kasts will now be closed. Please restart.")

            onAccepted: {
                Qt.quit();
            }
        }
    }

    Component {
        id: restoreFailedDialogComponent

        Kirigami.PromptDialog {
            standardButtons: Kirigami.Dialog.Close
            closePolicy: Kirigami.Dialog.NoAutoClose
            dialogType: Kirigami.PromptDialog.Error

            title: KI18n.i18nc("@title of dialog box", "Restoring backup database failed")

            onAccepted: {
                close();
            }
        }
    }
}
