import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Settings

// The library's settings row: title and supporting text, the row's own control on the right (or under the text where it would
// crowd it). A row is clickable only when the click does something. first/last give the group's outer corners.
SettingsRow {
    id: row
    property alias detail: row.subtitle
    property alias detailColor: row.subtitleColor
    property alias restColor: row.rowColor
    property alias selected: row.active
    property alias interactive: row.clickable
    property bool first: false
    property bool last: false
    property string alertText: ""
    signal alertLink(string link)

    topRadius: first ? Style.groupedListOuterRadius : Style.groupedListInnerRadius
    bottomRadius: last ? Style.groupedListOuterRadius : Style.groupedListInnerRadius
    rowColor: Style.hostChipSurface
    body: Loader {
        width: parent.width
        active: row.alertText !== ""
        visible: active
        sourceComponent: LineText { text: row.alertText; textFormat: Text.StyledText; color: Style.error; linkColor: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone; onLinkActivated: l => row.alertLink(l) }
    }
    // Every control sits on the row's centre line, a button as much as a field.
    // A dialog or menu declared in the row is no control: its parent is the window's overlay, with every open popup in it.
    readonly property Item slot: {
        for (let i = 0; i < trailing.length; i++)
            if (trailing[i] instanceof Item)
                return trailing[i].parent;
        return null;
    }
    readonly property var controls: slot ? slot.children : []
    onControlsChanged: { for (let i = 0; i < controls.length; i++) controls[i].anchors.verticalCenter = slot.verticalCenter; }
}
