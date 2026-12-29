import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's display list (docs: Displays), used by the volume popup's dialog and Settings > Displays. Per display: the toggle
// (Display now / Stop display, for the selected zone), the dropdown (Display now, Start on playback, Don't start on playback),
// Rename display, and the Core's own enabled and lyrics switches where the display has them (supportsEnabled / supportsLyrics).
Column {
    id: root
    spacing: 2
    function modeText(d) { return d.automatic ? "Start on playback" : "Don't start on playback"; }
    function shotMenu() { if (rep.itemAt(0)) rep.itemAt(0).openModeMenu(); }
    function shotRename() { if (rep.itemAt(0)) { rename.get().oid = rep.itemAt(0).d.oid; rename.get().ask(rep.itemAt(0).d.name); } }

    LineText {
        visible: (Roon.displays || []).length === 0
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.onSurfaceVariant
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
            height: body.height + Style.spacingL * 2
            first: index === 0
            last: index === rep.count - 1
            interactive: false
            selected: !!d.active
            Column {
                id: body
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingS
                Item {
                    width: parent.width
                    height: 48
                    DIcon {
                        id: di
                        size: Style.iconSize
                        anchors.verticalCenter: parent.verticalCenter
                        name: dr.d.type === "Chromecast" ? "cast" : "tv"
                        color: dr.selected ? Style.onSecondaryContainer : Style.onSurfaceVariant
                    }
                    Column {
                        anchors.left: di.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: onLabel.left
                        anchors.rightMargin: Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        LineText {
                            width: parent.width
                            text: dr.d.name
                            font.pixelSize: Style.fontSizeLarge
                            font.weight: Style.fontWeightMedium
                            color: dr.selected ? Style.onSecondaryContainer : Style.onSurface
                        }
                        LineText {
                            width: parent.width
                            text: dr.d.activeOnCurrent ? "Showing now · " + dr.d.type
                                : dr.d.activeZoneName ? "Showing " + dr.d.activeZoneName + " · " + dr.d.type
                                : dr.d.type
                            font.pixelSize: Style.fontSizeSmall
                            color: dr.selected ? Style.onSecondaryContainer : Style.onSurfaceVariant
                        }
                    }
                    // Display now / Stop display, for the selected zone.
                    LineText { id: onLabel; anchors.right: onSwitch.left; anchors.rightMargin: Style.spacingXS; anchors.verticalCenter: parent.verticalCenter; text: "Display on"; font.pixelSize: Style.fontSizeSmall; color: dr.selected ? Style.onSecondaryContainer : Style.onSurfaceVariant }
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
                    spacing: Style.spacingS
                    LoomButton {
                        id: modeBtn
                        variant: dr.selected ? "outlined" : "tonal"   // a tonal pill vanishes into the active row's secondary container
                        buttonHeight: Style.buttonHeightXS
                        text: root.modeText(dr.d)
                        iconName: "arrow_drop_down"
                        iconTrailing: true
                        onClicked: modeMenu.open()
                        ActionMenu {
                            id: modeMenu
                            y: modeBtn.height + Style.spacingXS
                            items: [
                                { text: "Display now", icon: "play_circle", action: "now" },
                                { text: "Start on playback", icon: "play_arrow", action: "start", checked: !!dr.d.automatic },
                                { text: "Don't start on playback", icon: "pause_circle", action: "manual", checked: !dr.d.automatic }
                            ].concat(dr.d.active ? [{ separator: true }, { text: "Stop display", icon: "stop_circle", action: "stop" }] : [])
                            onTriggered: a => Roon.setDisplayMode(dr.d.oid, a)
                        }
                    }
                    LoomButton {
                        variant: "text"
                        buttonHeight: Style.buttonHeightXS
                        iconName: "edit"
                        text: "Rename display"
                        onClicked: { rename.get().oid = dr.d.oid; rename.get().ask(dr.d.name); }
                    }
                    // Roon's display settings menu (menu_display_settings): Disable / Enable display, Enable lyrics.
                    LoomIconButton {
                        id: dispMore
                        visible: !!dr.d.supportsEnabled || !!dr.d.supportsLyrics
                        iconName: "settings"
                        tooltipText: "Display settings"
                        onClicked: dispMenu.open()
                        ActionMenu {
                            id: dispMenu
                            y: dispMore.height
                            items: (dr.d.supportsEnabled ? [dr.d.enabled ? { text: "Disable display", icon: "tv_off", action: "disable" } : { text: "Enable display", icon: "tv", action: "enable" }] : [])
                                   .concat(dr.d.supportsLyrics ? [{ text: "Enable lyrics", icon: "lyrics", action: "lyrics", checked: !!dr.d.lyrics }] : [])
                            onTriggered: a => {
                                if (a === "lyrics") Roon.setDisplayLyrics(dr.d.oid, !dr.d.lyrics);
                                else Roon.setDisplayEnabled(dr.d.oid, a === "enable");
                            }
                        }
                    }
                }
            }
        }
    }
    Lazy {
        id: rename
        TextPrompt {
            property string oid
            heading: "Rename display"
            label: "Display name"
            confirmText: "Save"
            onAccepted: text => Roon.renameDisplay(oid, text)
        }
    }
}
