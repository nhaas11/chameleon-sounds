// SPDX-License-Identifier: MIT
// One sound in the list: a stripe and chip in its category's colour, name and what it is, a compact
// waveform in the same colours, length and format.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Sounds

QQC2.ItemDelegate {
    id: row

    required property int index
    required property string path
    required property string name
    required property string label
    required property string description
    required property string category
    required property string collection
    required property string durationText
    required property string formatText
    required property string musicKey
    required property var bpm
    required property real hue

    signal selected(bool play)
    signal playRequested()
    signal detailsRequested()

    readonly property bool current: ListView.isCurrentItem
    readonly property bool isPlaying: Player.source === path
    readonly property bool roomy: width > Kirigami.Units.gridUnit * 34
    // Colours: brighter on dark themes, deeper on light ones; a second shade for the waveform's fade
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    readonly property color tint: Qt.hsla(hue, dark ? 0.62 : 0.6, dark ? 0.64 : 0.42, 1)
    readonly property color tint2: Qt.hsla((hue + 0.09) % 1, dark ? 0.7 : 0.62, dark ? 0.7 : 0.46, 1)
    readonly property color textColor: highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor

    width: ListView.view ? ListView.view.width : 0
    highlighted: current
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing
    leftPadding: Kirigami.Units.largeSpacing

    onClicked: { ListView.view.forceActiveFocus(); selected(App.autoplay) }
    onDoubleClicked: playRequested()

    // The category's colour down the left edge
    Rectangle {
        x: Kirigami.Units.smallSpacing / 2
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: parent.height - Kirigami.Units.smallSpacing * 2
        radius: 1.5
        color: row.tint
        opacity: row.isPlaying || row.current ? 1 : 0.75
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        // Play button: a filled circle in the sound's colour while it plays
        QQC2.AbstractButton {
            id: playButton
            Layout.preferredWidth: Math.round(Kirigami.Units.gridUnit * 1.6)
            Layout.preferredHeight: Layout.preferredWidth
            text: row.isPlaying && Player.playing ? "Pause" : "Play"
            onClicked: {
                row.ListView.view.forceActiveFocus();
                if (row.isPlaying) Player.toggle();
                else row.playRequested();
            }
            background: Rectangle {
                radius: width / 2
                color: row.isPlaying ? row.tint : playButton.hovered ? Qt.alpha(row.tint, 0.25) : "transparent"
                border.width: row.isPlaying ? 0 : 1
                border.color: Qt.alpha(row.tint, row.hovered || row.current ? 0.9 : 0.35)
            }
            contentItem: Kirigami.Icon {
                source: row.isPlaying && Player.playing ? "media-playback-pause" : "media-playback-start"
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
                color: row.isPlaying ? "white" : row.highlighted ? Kirigami.Theme.highlightedTextColor : row.tint
                isMask: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            QQC2.Label {
                Layout.fillWidth: true
                text: row.label
                elide: Text.ElideRight
                font.weight: row.isPlaying ? Font.DemiBold : Font.Normal
                color: row.textColor
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                // The category as a small coloured chip
                Rectangle {
                    visible: chipText.text !== ""
                    implicitWidth: chipText.implicitWidth + Kirigami.Units.smallSpacing * 2
                    implicitHeight: chipText.implicitHeight + 2
                    Layout.maximumWidth: row.width * 0.3
                    radius: height / 2
                    color: row.highlighted ? Qt.alpha(Kirigami.Theme.highlightedTextColor, 0.2) : Qt.alpha(row.tint, row.dark ? 0.22 : 0.16)
                    QQC2.Label {
                        id: chipText
                        anchors.fill: parent
                        anchors.leftMargin: Kirigami.Units.smallSpacing
                        anchors.rightMargin: Kirigami.Units.smallSpacing
                        verticalAlignment: Text.AlignVCenter
                        text: row.category !== "" ? row.category : row.collection      // else its pack
                        elide: Text.ElideRight
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
                        font.weight: Font.DemiBold
                        color: row.highlighted ? Kirigami.Theme.highlightedTextColor : row.tint
                    }
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: row.description
                    elide: Text.ElideRight
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    color: row.textColor
                    visible: text !== ""
                }
            }
        }

        QQC2.Label {
            text: [row.musicKey, row.bpm ? row.bpm + " BPM" : ""].filter(s => s !== "").join("  ")
            visible: row.roomy && text !== ""
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 0.85
            font.weight: Font.DemiBold
            color: row.highlighted ? Kirigami.Theme.highlightedTextColor : row.tint2
        }

        Waveform {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 9
            Layout.preferredHeight: Kirigami.Units.gridUnit * 1.7
            visible: row.roomy
            source: row.path
            progress: row.isPlaying ? Player.progress : -1
            color: row.highlighted ? Qt.alpha(Kirigami.Theme.highlightedTextColor, 0.6) : Qt.alpha(row.tint, row.isPlaying ? 0.4 : 0.7)
            endColor: row.highlighted ? Qt.alpha(Kirigami.Theme.highlightedTextColor, 0.6) : Qt.alpha(row.tint2, row.isPlaying ? 0.4 : 0.7)
            playedColor: row.highlighted ? Kirigami.Theme.highlightedTextColor : row.tint
            playedEndColor: row.highlighted ? Kirigami.Theme.highlightedTextColor : row.tint2
        }

        QQC2.Label {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 3
            horizontalAlignment: Text.AlignRight
            text: row.durationText
            font.features: { "tnum": 1 }
            color: row.textColor
        }

        QQC2.Label {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 7
            text: row.formatText
            visible: row.width > Kirigami.Units.gridUnit * 44
            elide: Text.ElideRight
            font: Kirigami.Theme.smallFont
            opacity: 0.6
            color: row.textColor
        }
    }

    // Right click: what you can do with the file
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: { row.selected(false); menu.popup() }
    }
    // Drag the file out: into a video editor, a DAW or a folder
    DragHandler {
        target: null
        dragThreshold: Kirigami.Units.gridUnit
        onActiveChanged: if (active) App.startDrag(row.path, row)
    }

    QQC2.Menu {
        id: menu
        QQC2.MenuItem { text: "Play"; icon.name: "media-playback-start"; onTriggered: row.playRequested() }
        QQC2.MenuItem { text: "Show in Folder"; icon.name: "document-open-folder"; onTriggered: App.showInFolder(row.path) }
        QQC2.MenuItem { text: "Copy File"; icon.name: "edit-copy"; onTriggered: App.copyFile(row.path) }
        QQC2.MenuItem { text: "Open With Default App"; icon.name: "document-open"; onTriggered: App.openWithDefaultApp(row.path) }
        QQC2.MenuSeparator {}
        QQC2.MenuItem { text: "Details"; icon.name: "documentinfo"; onTriggered: row.detailsRequested() }
    }
}
