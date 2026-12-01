import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's display list (docs: Displays), used by the volume popup's dialog and Settings > Displays. Per display: the toggle
// (Display now / Stop display, for the selected zone), the dropdown (Display now, Start on playback, Don't start on playback),
// Rename display, and the Core's own enabled and lyrics switches where the display has them (supportsEnabled / supportsLyrics).
Column {
    id: root
    spacing: 2
    function modeText(d) { return d.automatic ? "Start on playback" : "Don't start on playback"; }
    function shotMenu() { if (rep.itemAt(0)) rep.itemAt(0).openModeMenu(); }
    function shotRename() { if (rep.itemAt(0)) { rename.oid = rep.itemAt(0).d.oid; rename.ask(rep.itemAt(0).d.name); } }

    StyledText {
        visible: (Roon.displays || []).length === 0
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Theme.onSurfaceVariant
        text: "No available displays."
    }
    Repeater {
        id: rep
        model: Roon.displays || []
        delegate: ListRow {
            id: dr
            required property var modelData
            required property int index
            readonly property var d: modelData
            function openModeMenu() { modeMenu.open(); }
            width: root.width
            height: body.height + Ui.spacingL * 2
            first: index === 0
            last: index === rep.count - 1
            interactive: false
            restColor: Theme.surfaceContainerLow
            selected: !!d.active
            Column {
                id: body
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                Item {
                    width: parent.width
                    height: 48
                    DIcon {
                        id: di
                        anchors.verticalCenter: parent.verticalCenter
                        name: dr.d.type === "Chromecast" ? "cast" : "tv"
                        color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                    }
                    Column {
                        anchors.left: di.right
                        anchors.leftMargin: Ui.spacingM
                        anchors.right: onLabel.left
                        anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText {
                            width: parent.width
                            text: dr.d.name
                            font.pixelSize: Ui.fontSizeLarge
                            font.weight: Ui.fontWeightMedium
                            color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurface
                        }
                        StyledText {
                            width: parent.width
                            text: dr.d.activeOnCurrent ? "Showing now · " + dr.d.type
                                : dr.d.activeZoneName ? "Showing " + dr.d.activeZoneName + " · " + dr.d.type
                                : dr.d.type
                            font.pixelSize: Ui.fontSizeSmall
                            color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        }
                    }
                    // Display now / Stop display, for the selected zone.
                    StyledText { id: onLabel; anchors.right: onSwitch.left; anchors.rightMargin: Ui.spacingXS; anchors.verticalCenter: parent.verticalCenter; text: "Display on"; font.pixelSize: Ui.fontSizeSmall; color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                    DToggle {
                        id: onSwitch
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: !!dr.d.active
                        Accessible.name: "Display on"
                        onToggled: on => Roon.setDisplayMode(dr.d.oid, on ? "now" : "stop")
                    }
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    DButton {
                        id: modeBtn
                        variant: "tonal"
                        buttonHeight: Ui.buttonHeightXS
                        text: root.modeText(dr.d)
                        iconName: "arrow_drop_down"
                        iconTrailing: true
                        onClicked: modeMenu.open()
                        DMenu {
                            id: modeMenu
                            y: modeBtn.height + Ui.spacingXS
                            items: [
                                { text: "Display now", icon: "play_circle", action: "now" },
                                { text: "Start on playback", icon: "play_arrow", action: "start", checked: !!dr.d.automatic },
                                { text: "Don't start on playback", icon: "pause_circle", action: "manual", checked: !dr.d.automatic }
                            ].concat(dr.d.active ? [{ separator: true }, { text: "Stop display", icon: "stop_circle", action: "stop" }] : [])
                            onTriggered: a => Roon.setDisplayMode(dr.d.oid, a)
                        }
                    }
                    DButton {
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
                        iconName: "edit"
                        text: "Rename display"
                        onClicked: { rename.oid = dr.d.oid; rename.ask(dr.d.name); }
                    }
                    Item {
                        visible: !!dr.d.supportsEnabled
                        width: enRow.implicitWidth; height: Ui.buttonHeightXS
                        Row {
                            id: enRow
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXS
                            StyledText { text: "Enabled"; anchors.verticalCenter: parent.verticalCenter; color: Theme.onSurfaceVariant }
                            DToggle { checked: !!dr.d.enabled; anchors.verticalCenter: parent.verticalCenter; Accessible.name: "Enabled"; onToggled: on => Roon.setDisplayEnabled(dr.d.oid, on) }
                        }
                    }
                    Item {
                        visible: !!dr.d.supportsLyrics
                        width: lyRow.implicitWidth; height: Ui.buttonHeightXS
                        Row {
                            id: lyRow
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXS
                            StyledText { text: "Lyrics"; anchors.verticalCenter: parent.verticalCenter; color: Theme.onSurfaceVariant }
                            DToggle { checked: !!dr.d.lyrics; anchors.verticalCenter: parent.verticalCenter; Accessible.name: "Lyrics"; onToggled: on => Roon.setDisplayLyrics(dr.d.oid, on) }
                        }
                    }
                }
            }
        }
    }
    TextPrompt {
        id: rename
        property string oid
        heading: "Rename display"
        label: "Display name"
        confirmText: "Save"
        onAccepted: text => Roon.renameDisplay(oid, text)
    }
}
