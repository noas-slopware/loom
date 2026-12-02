import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Manage Tags for the open album (or, target "genre", the open genre page): every tag
// with a check for the ones it has (smart tags fill themselves, so they're read-only), plus
// "New tag". M3E menu surface.
Popup {
    id: root
    focus: true
    property string target: "album"
    property string kind: ""   // "" = the open album/target page
    property string oid: ""
    // A selection's tags (the bar's ⋯ > Add to tag): the picker names every item at once.
    property var oids: []
    // The queue's Add to tag (docs: Queue tags and export): kind "queueAll" with scope previous | upcoming | all.
    property string scope: "all"
    readonly property bool forQueue: kind === "queueAll"
    width: 320
    height: Math.min(480, content.implicitHeight + padding * 2)
    padding: Ui.spacingS
    margins: Ui.spacingS
    background: Rectangle {
        color: Theme.surfaceContainerLow
        radius: Theme.radius("l")
        border.width: 1
        border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
    }
    onAboutToShow: forQueue ? Roon.loadTagsForQueue(scope) : oids.length > 0 ? Roon.muse("loadTagsFor", { kind: kind, oids: oids }) : kind ? Roon.loadTagsFor(kind, oid) : (target && target !== "album" ? Roon.loadTagsFor(target, "") : Roon.loadTags())

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        id: content
        spacing: Ui.spacingS
        StyledText { leftPadding: Ui.spacingS; topPadding: Ui.spacingXS; text: "Manage tags"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
        // popup_tag_picker's profile drop-down: your tags, "Shared Tags" and other profiles' tags (tag rows carry
        // profile, profileName, shared, mine).
        ChoiceField {
            visible: root.groupOptions.length > 1
            width: parent.width
            options: root.groupOptions
            value: root.group
            onChoose: v => root.group = v
        }
        DTextField { id: tagFilter; width: parent.width; placeholder: "Filter" }
        // New tag: type a name, Enter or Add creates it and tags the target.
        Rectangle {
            visible: !root.forQueue
            width: parent.width
            height: visible ? 44 : 0
            radius: Theme.radius("s")
            color: Theme.surfaceContainerHighest
            TextInput {
                id: newTag
                anchors.left: parent.left
                anchors.right: addButton.left
                anchors.leftMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeMedium
                color: Theme.onSurface
                clip: true
                onAccepted: addButton.clicked()
                StyledText {
                    visible: !newTag.text && !newTag.activeFocus
                    text: "New tag"
                    color: Theme.onSurfaceVariant
                }
            }
            DIconButton {
                id: addButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "add"
                enabled: newTag.text.trim() !== ""
                tooltip: "Create and add"
                onClicked: { Roon.createTagForAlbum(newTag.text); newTag.text = ""; }
            }
        }
        ListView {
            width: parent.width
            height: Math.min(contentHeight, 360)
            clip: true
            spacing: 2
            model: (Roon.tags || []).filter(t => root.inGroup(t) && (tagFilter.text.trim() === "" || String(t.name).toLowerCase().indexOf(tagFilter.text.trim().toLowerCase()) >= 0))
            boundsBehavior: Flickable.StopAtBounds
            SmoothWheel {}
            delegate: ListRow {
                id: tagRow
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 48
                first: index === 0
                last: index === ListView.view.count - 1
                selected: on
                enabled: modelData.editable
                opacity: modelData.editable ? 1 : 0.6
                // A tag only some of the tracks have (partial) goes onto all of them.
                // Roon applies the picks on Save (gettags / savetags); until then they are kept here.
                readonly property bool on: root.pending[modelData.oid] !== undefined ? root.pending[modelData.oid] : !!modelData.checked
                onClicked: { const p = Object.assign({}, root.pending); const v = !on; if (v === !!modelData.checked && !modelData.partial) delete p[modelData.oid]; else p[modelData.oid] = v; root.pending = p; }
                DIcon {
                    id: check
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property bool some: root.pending[tagRow.modelData.oid] === undefined && !!tagRow.modelData.partial
                    name: tagRow.on ? "check_box" : some ? "indeterminate_check_box" : "check_box_outline_blank"
                    filled: tagRow.on || some
                    color: tagRow.on || some ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                }
                StyledText {
                    anchors.left: check.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: count.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: tagRow.modelData.name + (tagRow.modelData.editable ? "" : " · smart")
                }
                StyledText {
                    id: count
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: tagRow.on ? "All" : check.some ? "Some" : ""
                    color: Theme.onSurfaceVariant
                }
            }
        }
        StyledText {
            visible: Roon.tags.length === 0
            leftPadding: Ui.spacingS
            bottomPadding: Ui.spacingS
            text: "You have no tags."
            color: Theme.onSurfaceVariant
        }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { variant: "text"; text: "Cancel"; buttonHeight: Ui.buttonHeightXS; onClicked: root.close() }
            DButton { variant: "filled"; text: "Save"; buttonHeight: Ui.buttonHeightXS; enabled: Object.keys(root.pending).length > 0
                onClicked: { for (const k of Object.keys(root.pending)) Roon.tagTarget(k, root.pending[k]); root.pending = ({}); root.close(); } }
        }
    }
    property var pending: ({})
    property string group: "mine"
    function groupOf(t) { return t.mine === false ? (t.shared ? "shared" : "p:" + String(t.profile)) : "mine"; }
    function inGroup(t) { return groupOf(t) === group; }
    readonly property var groupOptions: {
        const seen = {};
        const out = [{ value: "mine", label: "My tags" }];
        const l = Roon.tags || [];
        for (let i = 0; i < l.length; ++i) {
            const g = groupOf(l[i]);
            if (g === "mine" || seen[g])
                continue;
            seen[g] = true;
            out.push({ value: g, label: g === "shared" ? "Shared Tags" : String(l[i].profileName || "Profile") });
        }
        return out;
    }
    onClosed: { pending = ({}); group = "mine"; }
}
