import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's popup_edit_credits: "Sort by" Name / Role, "Roon and file tag credits" (tap a row to remove it, again to
// restore) and "Additional credits", "Add credit" (popup_artist_picker, then popup_role_picker "Choose role"), "Done".
// The single editor saves the set it ends with (credits {values}); the multi editor its adds and removes.
LoomDialog {
    id: root
    property var base: []          // [{performer, role, type}]
    property var removed: []       // keys of base rows marked removed
    property var added: []         // [{performer, role}]
    property string sortBy: "name"
    property string itemWord: "album"
    property var pending: null     // the artist chosen, waiting for its role
    signal done(var values, var adds, var removes)
    heading: "Edit credits"
    dialogWidth: 560
    function keyOf(c) { return (c.performer.id || c.performer.name) + "|" + c.role; }
    function begin(b, current, word) {
        base = b || [];
        itemWord = word || "album";
        const cur = (current || base).map(keyOf);
        removed = base.filter(c => cur.indexOf(keyOf(c)) < 0).map(keyOf);
        const bk = base.map(keyOf);
        added = (current || []).filter(c => bk.indexOf(keyOf(c)) < 0);
        open();
    }
    function sorted(l) { return l.slice().sort((a, b) => { const x = sortBy === "name" ? a.performer.name : a.role, y = sortBy === "name" ? b.performer.name : b.role; return String(x).localeCompare(String(y)); }); }
    function toggle(c) { const k = keyOf(c); removed = removed.indexOf(k) >= 0 ? removed.filter(x => x !== k) : removed.concat([k]); }
    function finish() {
        const kept = base.filter(c => removed.indexOf(keyOf(c)) < 0).map(c => ({ performer: { id: c.performer.id, name: c.performer.name }, role: c.role }));
        done(kept.concat(added), added, base.filter(c => removed.indexOf(keyOf(c)) >= 0));
        close();
    }
    component CreditRow: ListRow {
        id: cr
        property var credit
        property bool struck: false
        signal hit
        width: parent ? parent.width : 0
        height: 52
        onClicked: cr.hit()
        CoverArt { id: av; width: 32; height: 32; circle: true; anchors.verticalCenter: parent.verticalCenter; imageKey: cr.credit.performer.image || ""; placeholderIcon: "person"; requestSize: 64 }
        Column {
            anchors.left: av.right; anchors.leftMargin: Style.spacingM; anchors.right: mark.left; anchors.verticalCenter: parent.verticalCenter
            opacity: cr.struck ? 0.45 : 1
            LineText { width: parent.width; text: cr.credit.performer.name || ""; font.strikeout: cr.struck }
            LineText { width: parent.width; text: cr.credit.role || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
        }
        DIcon { id: mark; size: Style.iconSize; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: cr.struck ? "undo" : "close"; color: Style.onSurfaceVariant }
    }
    Row {
        spacing: Style.spacingS
        LineText { text: "Sort by"; anchors.verticalCenter: parent.verticalCenter; color: Style.onSurfaceVariant }
        ConnectedButtonGroup { buttonHeight: Style.buttonHeightXS; value: root.sortBy; options: [{ text: "Name", value: "name" }, { text: "Role", value: "role" }]; onSelected: v => root.sortBy = v }
    }
    LineText { visible: root.base.length === 0 && root.added.length === 0; text: "No credits for this " + root.itemWord; color: Style.onSurfaceVariant }
    LineText { visible: root.base.length > 0; text: "Roon and file tag credits"; font.weight: Style.fontWeightMedium; color: Style.primary }
    Column {
        width: parent.width
        spacing: 2
        Repeater { model: root.sorted(root.base); delegate: CreditRow { required property var modelData; credit: modelData; struck: root.removed.indexOf(root.keyOf(modelData)) >= 0; onHit: root.toggle(modelData) } }
    }
    LineText { visible: root.added.length > 0; text: "Additional credits"; font.weight: Style.fontWeightMedium; color: Style.primary }
    Column {
        width: parent.width
        spacing: 2
        Repeater { model: root.sorted(root.added); delegate: CreditRow { required property var modelData; credit: modelData; onHit: root.added = root.added.filter(c => root.keyOf(c) !== root.keyOf(modelData)) } }
    }
    buttons: [
        LoomButton { variant: "text"; iconName: "add"; text: "Add credit"; onClicked: picker.get().begin() },
        LoomButton { variant: "filled"; text: "Done"; onClicked: root.finish() }
    ]
    Lazy { id: picker; ArtistPicker { onPicked: p => { root.pending = p; roles.get().begin(); } } }
    // popup_role_picker: "Choose role", a filter, the Core's credit roles.get().
    Lazy {
        id: roles
        LoomDialog {
            id: roles
            readonly property var pk: Roon.editPicker || ({})
            readonly property var items: pk.kind === "roles" ? pk.items || [] : []
            heading: "Choose role"
            dialogWidth: 400
            bodySpacing: 2
            function begin() { roleFilter.text = ""; Roon.muse("editPicker", { kind: "roles", filter: "" }); open(); }
            DSearchField { id: roleFilter; width: parent.width; placeholderText: "Filter"; onTextEdited: Roon.muse("editPicker", { kind: "roles", filter: text.trim() }) }
            Repeater {
                model: roles.items
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    width: roles.availableWidth
                    height: 44
                    first: index === 0
                    last: index === roles.items.length - 1
                    onClicked: { roles.close(); root.added = root.added.concat([{ performer: root.pending, role: modelData.name }]); }
                    LineText { anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: roles.close() } ]
            onClosed: Roon.muse("editPickerClear")
        }
    }
}
