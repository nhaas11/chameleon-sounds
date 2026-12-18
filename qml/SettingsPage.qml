// SPDX-License-Identifier: MIT
// Settings: the library folders, scanning, play on select.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Sounds

Kirigami.Dialog {
    id: dialog

    title: "Settings"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    function addFolder() {
        folderDialog.open();
    }

    FolderDialog {
        id: folderDialog
        title: "Choose a Folder with Sounds"
        onAccepted: Library.addFolder(selectedFolder)
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.Heading { text: "Library folders"; level: 4 }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            opacity: 0.7
            text: "Every sound in these folders and the folders inside them is found by its name, folders and metadata. Files aren't changed."
        }
        Repeater {
            model: Library.folders
            delegate: RowLayout {
                required property string modelData
                Layout.fillWidth: true
                Kirigami.Icon {
                    source: "folder-sound"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: modelData
                    elide: Text.ElideMiddle
                }
                QQC2.ToolButton {
                    icon.name: "list-remove"
                    display: QQC2.AbstractButton.IconOnly
                    text: "Remove from Library"
                    onClicked: Library.removeFolder(modelData)
                    QQC2.ToolTip.text: text + " (the files stay where they are)"
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }
        RowLayout {
            QQC2.Button {
                text: "Add Folder…"
                icon.name: "folder-add"
                onClicked: folderDialog.open()
            }
            QQC2.Button {
                text: Library.scanning ? "Stop Scan" : "Scan Again"
                icon.name: Library.scanning ? "process-stop" : "view-refresh"
                enabled: Library.folders.length > 0
                onClicked: Library.scanning ? Library.stopScan() : Library.rescan()
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            text: Library.scanStatus
            visible: text !== ""
        }

        Kirigami.Separator { Layout.fillWidth: true }

        QQC2.CheckBox {
            text: "Play sounds when selected"
            checked: App.autoplay
            onToggled: App.autoplay = checked
        }
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            opacity: 0.7
            font: Kirigami.Theme.smallFont
            text: "Arrow keys move through the list, Space plays or pauses, Left and Right skip, Ctrl+F searches. Drag a sound into your video editor or a folder."
        }

        Kirigami.Separator { Layout.fillWidth: true }
        QQC2.Label {
            opacity: 0.6
            font: Kirigami.Theme.smallFont
            text: "Chameleon Sounds " + App.version + " · part of Chameleon Tweaks"
        }
    }
}
