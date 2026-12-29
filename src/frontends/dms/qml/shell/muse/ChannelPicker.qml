import QtQuick
import Loom
import qs.DCommon.Common

// PEQ's "Apply to channels:" checkbox list. Channels flagged `hidden` stay out of it unless
// the filter's "Show all channels" switch is on. Each box is dspSet {oid: channel, prop: IsEnabled}.
Column {
    id: root
    property var channels: []
    property bool showAll: false
    readonly property var shown: (channels || []).filter(c => showAll || !c.hidden)
    spacing: 0
    visible: shown.length > 0
    LineText { text: "Apply to channels:"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; bottomPadding: Style.spacingXS }
    Flow {
        width: parent.width
        Repeater {
            model: root.shown
            delegate: DCheck {
                required property var modelData
                width: 150
                text: modelData.name || ("Channel " + (modelData.channel + 1))
                checked: !!modelData.enabled
                onToggled: on => Roon.muse("dspSet", { oid: modelData.oid, prop: "IsEnabled", value: on })
            }
        }
    }
}
