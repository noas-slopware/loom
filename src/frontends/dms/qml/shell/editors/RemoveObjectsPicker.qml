import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's popup_remove_objects_picker: the caller's title ("Remove credits", "Remove primary artist links"), "Filter", rows
// with picture, title and subtitle; a tap marks one for removal; "Done" reports the marked ones.
LoomDialog {
    id: root
    property var items: []         // [{key, image, title, subtitle, value}]
    property var marked: []
    property string filter: ""
    signal done(var values)
    dialogWidth: 460
    bodySpacing: 2
    function begin(title, list, already) { heading = title; items = list || []; marked = (already || []).slice(); filter = ""; open(); }
    readonly property var shown: items.filter(i => filter === "" || (i.title + " " + (i.subtitle || "")).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    DSearchField { width: parent.width; placeholderText: "Filter"; onTextEdited: root.filter = text.trim() }
    Repeater {
        model: root.shown
        delegate: ListRow {
            id: r
            required property var modelData
            required property int index
            readonly property bool on: root.marked.indexOf(modelData.key) >= 0
            width: root.availableWidth
            height: 52
            first: index === 0
            last: index === root.shown.length - 1
            selected: on
            onClicked: root.marked = on ? root.marked.filter(k => k !== modelData.key) : root.marked.concat([modelData.key])
            CoverArt { id: av; width: 36; height: 36; circle: true; imageKey: r.modelData.image || ""; placeholderIcon: "person"; requestSize: 72; anchors.verticalCenter: parent.verticalCenter }
            Column {
                anchors.left: av.right; anchors.leftMargin: Style.spacingM; anchors.right: mark.left; anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: r.modelData.title; font.strikeout: r.on }
                LineText { width: parent.width; visible: !!r.modelData.subtitle; text: r.modelData.subtitle || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            }
            DIcon { id: mark; size: Style.iconSize; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: r.on ? "remove_circle" : "remove_circle_outline"; color: r.on ? Style.error : Style.onSurfaceVariant }
        }
    }
    buttons: [ LoomButton { variant: "filled"; text: "Done"; onClicked: { root.close(); root.done(root.items.filter(i => root.marked.indexOf(i.key) >= 0).map(i => i.value)); } } ]
}
