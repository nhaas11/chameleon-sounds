// SPDX-License-Identifier: MIT
// The sound that's playing: a round play button in the app's colours, its waveform in a gradient
// (click or drag to move through it), loop and volume, on a soft tint of the sound's colour.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Sounds

QQC2.ToolBar {
    id: bar

    property real hue: 0.46       // the playing sound's colour
    signal detailsRequested()

    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    readonly property color tint: Qt.hsla(hue, dark ? 0.62 : 0.6, dark ? 0.64 : 0.42, 1)
    readonly property color tint2: Qt.hsla((hue + 0.09) % 1, dark ? 0.7 : 0.62, dark ? 0.7 : 0.46, 1)
    // The app's own colours, from its icon
    readonly property color brandA: dark ? "#5fd4a0" : "#1f9e6e"
    readonly property color brandB: dark ? "#7cc7ff" : "#2b7fc4"

    position: QQC2.ToolBar.Footer
    visible: Player.source !== ""
    topPadding: Kirigami.Units.largeSpacing
    bottomPadding: Kirigami.Units.largeSpacing

    function time(ms) {
        const s = Math.max(0, Math.round(ms / 1000));
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }

    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(bar.tint, bar.dark ? 0.26 : 0.18) }
                GradientStop { position: 0.6; color: Qt.alpha(bar.tint2, 0.06) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: bar.tint }
                GradientStop { position: Math.max(0.001, Player.progress); color: bar.tint2 }
                GradientStop { position: Math.min(1, Player.progress + 0.001); color: Qt.alpha(bar.tint2, 0.15) }
                GradientStop { position: 1; color: Qt.alpha(bar.tint2, 0.15) }
            }
        }
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        // The big round play button
        QQC2.AbstractButton {
            id: play
            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
            Layout.preferredHeight: Layout.preferredWidth
            text: Player.playing ? "Pause" : "Play"
            onClicked: Player.toggle()
            scale: pressed ? 0.94 : hovered ? 1.05 : 1
            Behavior on scale { NumberAnimation { duration: Kirigami.Units.shortDuration } }
            background: Rectangle {
                radius: width / 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: bar.brandA }
                    GradientStop { position: 1; color: bar.brandB }
                }
            }
            contentItem: Kirigami.Icon {
                source: Player.playing ? "media-playback-pause" : "media-playback-start"
                color: "white"
                isMask: true
                implicitWidth: Kirigami.Units.iconSizes.smallMedium
                implicitHeight: Kirigami.Units.iconSizes.smallMedium
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                QQC2.Label {
                    text: Player.title
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: Player.collection === ""
                    Layout.maximumWidth: bar.width * 0.5
                }
                QQC2.Label {
                    text: Player.collection
                    color: bar.tint
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    visible: text !== ""
                }
                QQC2.Label {
                    text: Player.error !== "" ? Player.error : bar.time(Player.position) + " / " + bar.time(Player.duration)
                    color: Player.error !== "" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    opacity: Player.error !== "" ? 1 : 0.75
                    font.features: { "tnum": 1 }
                }
            }

            Waveform {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                source: Player.source
                progress: Player.progress
                color: Qt.alpha(bar.tint, 0.3)
                endColor: Qt.alpha(bar.tint2, 0.3)
                playedColor: bar.tint
                playedEndColor: bar.tint2

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onPressed: (mouse) => Player.seekFraction(mouse.x / width)
                    onPositionChanged: (mouse) => { if (pressed) Player.seekFraction(mouse.x / width) }
                }
            }
        }

        QQC2.ToolButton {
            icon.name: "media-playlist-repeat"
            icon.color: Player.loop ? bar.tint : Kirigami.Theme.textColor
            display: QQC2.AbstractButton.IconOnly
            text: "Loop"
            checkable: true
            checked: Player.loop
            onToggled: Player.loop = checked
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        Kirigami.Icon {
            source: Player.volume === 0 ? "audio-volume-muted" : Player.volume < 0.4 ? "audio-volume-low" : "audio-volume-high"
            Layout.preferredWidth: Kirigami.Units.iconSizes.small
            Layout.preferredHeight: Kirigami.Units.iconSizes.small
            visible: bar.width > Kirigami.Units.gridUnit * 30
        }
        QQC2.Slider {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 5
            visible: bar.width > Kirigami.Units.gridUnit * 30
            from: 0
            to: 1
            value: Player.volume
            onMoved: Player.volume = value
        }
        QQC2.ToolButton {
            icon.name: "documentinfo"
            display: QQC2.AbstractButton.IconOnly
            text: "Details"
            onClicked: bar.detailsRequested()
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
