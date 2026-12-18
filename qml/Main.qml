// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Sounds

Kirigami.ApplicationWindow {
    id: root

    title: "Chameleon Sounds"
    width: Kirigami.Units.gridUnit * 64
    height: Kirigami.Units.gridUnit * 40
    minimumWidth: Kirigami.Units.gridUnit * 26
    minimumHeight: Kirigami.Units.gridUnit * 18

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None
    pageStack.initialPage: soundsPage

    property string selectedPath: ""
    property real playingHue: 0.46
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    // The app's own colours, from its icon
    readonly property color brandA: dark ? "#5fd4a0" : "#1f9e6e"
    readonly property color brandB: dark ? "#7cc7ff" : "#2b7fc4"
    function tint(hue) {
        return Qt.hsla(hue, dark ? 0.62 : 0.6, dark ? 0.64 : 0.42, 1);
    }
    readonly property bool wide: width > Kirigami.Units.gridUnit * 44

    // Select a row; play it too when asked (play-on-select, or the panel's next/previous)
    function select(row, play) {
        if (row < 0 || row >= Sounds.count) {
            return;
        }
        soundList.currentIndex = row;
        soundList.positionViewAtIndex(row, ListView.Contain);
        const sound = Sounds.details(row);
        selectedPath = sound.path;
        if (play) {
            playingHue = sound.hue;
            Player.play(sound.path, sound.name, sound.collection, sound.duration);
        }
    }
    function playRow(row) {
        select(row, true);
    }
    function showDetails(row) {
        detailsDialog.sound = Sounds.details(row);
        detailsDialog.open();
    }

    Connections {
        target: Player
        function onNextRequested() { root.select(soundList.currentIndex + 1, true) }
        function onPreviousRequested() { root.select(Math.max(0, soundList.currentIndex - 1), true) }
        function onRaiseRequested() { root.show(); root.raise(); root.requestActivate() }
    }
    Connections {
        target: Sounds
        // New results: keep the selected sound selected if it's still there
        function onReloaded() {
            const row = Sounds.indexOfPath(root.selectedPath);
            soundList.currentIndex = row;
            if (row >= 0) {
                soundList.positionViewAtIndex(row, ListView.Contain);
            } else {
                soundList.positionViewAtBeginning();
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Find, "Ctrl+L"]
        onActivated: { searchField.forceActiveFocus(); searchField.selectAll() }
    }
    Shortcut {
        sequence: "Ctrl+I"
        onActivated: if (soundList.currentIndex >= 0) root.showDetails(soundList.currentIndex)
    }

    SettingsPage { id: settingsDialog }
    DetailsDialog { id: detailsDialog }

    Kirigami.Page {
        id: soundsPage
        padding: 0
        title: "Sounds"

        header: QQC2.ToolBar {
            Kirigami.Theme.colorSet: Kirigami.Theme.Header
            Kirigami.Theme.inherit: false
            // The toolbar's colour, with a thin strip in the app's colours along its bottom
            background: Rectangle {
                color: Kirigami.Theme.backgroundColor
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 2
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: root.brandA }
                        GradientStop { position: 1; color: root.brandB }
                    }
                }
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.ToolButton {
                    icon.name: "sidebar-show-symbolic"
                    display: QQC2.AbstractButton.IconOnly
                    text: "Collections"
                    checkable: true
                    checked: App.showSidebar
                    visible: root.wide
                    onToggled: App.showSidebar = checked
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Kirigami.SearchField {
                    id: searchField
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 30
                    placeholderText: "Search sounds, e.g. wind loop or impact -metal"
                    onTextChanged: Sounds.text = text
                    Keys.onDownPressed: { soundList.forceActiveFocus(); if (soundList.currentIndex < 0) root.select(0, App.autoplay) }
                    Keys.onReturnPressed: { soundList.forceActiveFocus(); root.select(Math.max(0, soundList.currentIndex), App.autoplay) }
                    Component.onCompleted: { text = Sounds.text; forceActiveFocus() }
                }
                Item { Layout.fillWidth: true }
                QQC2.ToolButton {
                    icon.name: "view-filter"
                    text: Sounds.filtered ? "Filtered" : "Filter"
                    checkable: true
                    checked: Sounds.filtered
                    onClicked: { checked = Qt.binding(() => Sounds.filtered); filterMenu.popup(this, 0, height) }
                }
                QQC2.ToolButton {
                    icon.name: "view-sort"
                    text: "Sort"
                    display: root.wide ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
                    onClicked: sortMenu.popup(this, 0, height)
                }
                QQC2.ToolButton {
                    icon.name: "configure"
                    text: "Settings"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: settingsDialog.open()
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }

        QQC2.Menu {
            id: filterMenu
            QQC2.MenuSeparator { contentItem: Kirigami.Heading { text: "Length"; level: 5; opacity: 0.7 } }
            Repeater {
                model: ["Any length", "Under 1 second", "1 to 5 seconds", "5 to 30 seconds", "Over 30 seconds"]
                delegate: QQC2.MenuItem {
                    required property string modelData
                    required property int index
                    text: modelData
                    checkable: true
                    autoExclusive: true
                    checked: Sounds.length === index
                    onTriggered: Sounds.length = index
                }
            }
            QQC2.MenuSeparator { contentItem: Kirigami.Heading { text: "Channels"; level: 5; opacity: 0.7 } }
            Repeater {
                model: ["Any", "Mono", "Stereo", "Surround (more than two)"]
                delegate: QQC2.MenuItem {
                    required property string modelData
                    required property int index
                    text: modelData
                    checkable: true
                    checked: Sounds.channels === index
                    onTriggered: Sounds.channels = index
                }
            }
            QQC2.MenuSeparator { contentItem: Kirigami.Heading { text: "Format"; level: 5; opacity: 0.7 } }
            QQC2.MenuItem {
                text: "Any format"
                checkable: true
                checked: Sounds.format === ""
                onTriggered: Sounds.format = ""
            }
            Repeater {
                model: Library.formats
                delegate: QQC2.MenuItem {
                    required property string modelData
                    text: modelData.toUpperCase()
                    checkable: true
                    checked: Sounds.format === modelData
                    onTriggered: Sounds.format = modelData
                }
            }
            QQC2.MenuSeparator {}
            QQC2.MenuItem {
                text: "Clear Filters"
                icon.name: "edit-clear-all"
                enabled: Sounds.filtered
                onTriggered: Sounds.clearFilters()
            }
        }

        QQC2.Menu {
            id: sortMenu
            Repeater {
                model: ["Best match", "Name", "Shortest first", "Longest first", "Newest first"]
                delegate: QQC2.MenuItem {
                    required property string modelData
                    required property int index
                    text: modelData
                    checkable: true
                    checked: Sounds.sort === index
                    onTriggered: Sounds.sort = index
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Collections: each library folder, its vendors and their packs
            QQC2.ScrollView {
                Layout.fillHeight: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                Layout.preferredHeight: 0
                visible: App.showSidebar && root.wide && Library.folders.length > 0
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: collectionList
                    clip: true
                    model: Library.collections
                    header: QQC2.ItemDelegate {
                        width: ListView.view.width
                        text: "All Sounds"
                        icon.name: "folder-sound"
                        highlighted: Sounds.within === ""
                        onClicked: Sounds.within = ""
                        contentItem: RowLayout {
                            Kirigami.Icon { source: "folder-sound"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                            QQC2.Label { text: "All Sounds"; Layout.fillWidth: true; elide: Text.ElideRight }
                            QQC2.Label { text: Library.soundCount.toLocaleString(Qt.locale(), "f", 0); opacity: 0.6; font: Kirigami.Theme.smallFont }
                        }
                    }
                    delegate: QQC2.ItemDelegate {
                        id: collection
                        required property var modelData
                        width: ListView.view.width
                        leftPadding: Kirigami.Units.largeSpacing + modelData.depth * Kirigami.Units.gridUnit
                        highlighted: Sounds.within === modelData.path
                        onClicked: Sounds.within = modelData.path
                        QQC2.ToolTip.text: modelData.path
                        QQC2.ToolTip.visible: hovered && labelText.truncated
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Rectangle {
                                visible: collection.modelData.depth > 0
                                Layout.preferredWidth: collection.modelData.depth === 1 ? 10 : 7
                                Layout.preferredHeight: Layout.preferredWidth
                                Layout.rightMargin: Kirigami.Units.smallSpacing / 2
                                radius: width / 2
                                color: collection.highlighted ? Kirigami.Theme.highlightedTextColor : root.tint(App.hueFor(collection.modelData.label))
                            }
                            Kirigami.Icon {
                                visible: collection.modelData.depth === 0
                                source: "folder-sound"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Layout.preferredWidth
                            }
                            QQC2.Label {
                                id: labelText
                                text: collection.modelData.label
                                font.weight: collection.modelData.depth === 0 ? Font.DemiBold : Font.Normal
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            QQC2.Label {
                                text: collection.modelData.count.toLocaleString(Qt.locale(), "f", 0)
                                opacity: 0.6
                                font: Kirigami.Theme.smallFont
                            }
                        }
                    }
                }
            }
            Kirigami.Separator {
                Layout.fillHeight: true
                visible: collectionList.parent.visible
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                QQC2.ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // not the list's full height: otherwise a row is made for every sound before the page has its size
                    Layout.preferredHeight: 0
                    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                    ListView {
                        id: soundList
                        clip: true
                        model: Sounds
                        currentIndex: -1
                        keyNavigationEnabled: false
                        highlightMoveDuration: 0
                        reuseItems: true
                        activeFocusOnTab: true
                        delegate: SoundRow {
                            onSelected: (play) => root.select(index, play)
                            onPlayRequested: root.playRow(index)
                            onDetailsRequested: root.showDetails(index)
                        }

                        Keys.onUpPressed: root.select(Math.max(0, currentIndex - 1), App.autoplay)
                        Keys.onDownPressed: root.select(Math.min(count - 1, currentIndex + 1), App.autoplay)
                        Keys.onPressed: (event) => {
                            if (event.key === Qt.Key_PageDown || event.key === Qt.Key_PageUp) {
                                const rows = Math.max(1, Math.floor(height / Kirigami.Units.gridUnit / 2.6));
                                const step = event.key === Qt.Key_PageDown ? rows : -rows;
                                root.select(Math.max(0, Math.min(count - 1, currentIndex + step)), App.autoplay);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Space) {
                                if (Player.source === root.selectedPath && Player.source !== "") Player.toggle();
                                else root.playRow(currentIndex);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                root.playRow(currentIndex);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
                                Player.seek(Player.position + (event.key === Qt.Key_Left ? -2000 : 2000));
                                event.accepted = true;
                            } else if (event.text.length === 1 && event.text.trim() !== "" && !(event.modifiers & Qt.ControlModifier)) {
                                // typing in the list goes to the search field
                                searchField.forceActiveFocus();
                                searchField.text += event.text;
                                event.accepted = true;
                            }
                        }

                        Kirigami.PlaceholderMessage {
                            anchors.centerIn: parent
                            width: parent.width - Kirigami.Units.gridUnit * 4
                            visible: soundList.count === 0
                            icon.name: Library.folders.length === 0 ? "chameleon-sounds" : Library.scanning && Library.soundCount === 0 ? "view-refresh" : "edit-find"
                            text: Library.folders.length === 0 ? "Add your sound library"
                                : Library.scanning && Library.soundCount === 0 ? "Reading your library…"
                                : "No sounds match"
                            explanation: Library.folders.length === 0
                                ? "Choose the folder with your sound effects and music. Its sounds are found by their names, folders and the metadata in the files."
                                : Library.scanning && Library.soundCount === 0 ? Library.scanStatus
                                : "Try fewer or other words" + (Sounds.filtered ? ", or clear the filters." : ".")
                            helpfulAction: Library.folders.length === 0 ? addFolderAction : Sounds.filtered ? clearFiltersAction : null
                        }
                    }
                }

                // A quiet line: how many sounds, and what the scan is doing
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.smallSpacing
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    visible: Library.folders.length > 0
                    QQC2.Label {
                        text: Sounds.count.toLocaleString(Qt.locale(), "f", 0) + (Sounds.count === 1 ? " sound" : " sounds")
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                    QQC2.BusyIndicator {
                        running: Library.scanning
                        visible: running
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        Layout.preferredWidth: Layout.preferredHeight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: Library.scanning ? Library.scanStatus : ""
                        elide: Text.ElideRight
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                }
            }
        }

        footer: PlayerBar {
            hue: root.playingHue
            onDetailsRequested: {
                const row = Sounds.indexOfPath(Player.source);
                if (row >= 0) root.showDetails(row);
            }
        }
    }

    Kirigami.Action {
        id: addFolderAction
        text: "Add Folder…"
        icon.name: "folder-add"
        onTriggered: settingsDialog.addFolder()
    }
    Kirigami.Action {
        id: clearFiltersAction
        text: "Clear Filters"
        icon.name: "edit-clear-all"
        onTriggered: Sounds.clearFilters()
    }
}
