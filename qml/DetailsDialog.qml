// SPDX-License-Identifier: MIT
// Everything known about one sound.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Sounds

Kirigami.Dialog {
    id: dialog

    property var sound: ({})

    title: sound.name || ""
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing

    customFooterActions: [
        Kirigami.Action {
            text: "Show in Folder"
            icon.name: "document-open-folder"
            onTriggered: App.showInFolder(dialog.sound.path)
        },
        Kirigami.Action {
            text: "Copy File"
            icon.name: "edit-copy"
            onTriggered: App.copyFile(dialog.sound.path)
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Waveform {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 3
            source: dialog.sound.path || ""
            progress: Player.source === dialog.sound.path ? Player.progress : -1
            color: Qt.alpha(Kirigami.Theme.textColor, 0.35)
            playedColor: Kirigami.Theme.highlightColor
        }

        Kirigami.FormLayout {
            Layout.fillWidth: true
            Repeater {
                model: dialog.sound.fields || []
                delegate: QQC2.Label {
                    required property var modelData
                    Kirigami.FormData.label: modelData.label + ":"
                    text: modelData.value
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 22
                }
            }
        }
    }
}
