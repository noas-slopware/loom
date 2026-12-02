import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Manage Tags for a ⋯ menu's item (or, target "genre", the open genre page): every tag with
// a check for the ones it has (smart tags fill themselves, so they're read-only), plus a new tag.
SheetDialog {
    id: root
    property string target: "album"
    property string kind: ""      // "" = the open album / target page
    property string oid: ""

    function openFor(target, kind, oid, selection) {
        root.target = target || "album";
        root.kind = kind || "";
        root.oid = oid || "";
        newTag.text = "";
        if (selection)
            Roon.muse("loadTagsFor", Object.assign({ kind: root.kind }, selection));
        else if (root.kind)
            Roon.loadTagsFor(root.kind, root.oid);
        else if (root.target && root.target !== "album")
            Roon.loadTagsFor(root.target, "");
        else
            Roon.loadTags();
        open();
    }
    // The queue's own menu: tag every track of a scope (previous | upcoming | all); a tag some of them have shows partly checked.
    function openForQueue(scope) {
        root.target = "queue";
        root.kind = "queueAll";
        root.oid = "";
        newTag.text = "";
        Roon.loadTagsForQueue(scope);
        open();
    }
    function create() {
        const n = newTag.text.trim();
        if (n === "")
            return;
        Roon.createTagForAlbum(n);
        newTag.text = "";
    }


    // Roon's popup_tag_picker: changes are staged here and go out on "Save" (one tagTarget per changed tag); "Cancel" drops them.
    property var staged: ({})        // tag oid -> true (add) | false (remove)
    property string filterText: ""
    // The whose-tags drop-down ("My Tags" or a profile's name) and the "Shared Tags" switch (`hide_shared_tags`): tag rows carry
    // `mine`, `profile`, `profileName` and `shared`.
    property string profileSel: "mine"
    property bool showShared: true
    readonly property var profileChoices: {
        const out = [{ id: "mine", name: "My Tags" }], seen = {};
        for (const t of (Roon.tags || []))
            if (!t.mine && !t.shared && t.profile && !seen[t.profile]) {
                seen[t.profile] = true;
                out.push({ id: String(t.profile), name: t.profileName || String(t.profile) });
            }
        return out;
    }
    function ownerOk(t) {
        if (t.shared)
            return showShared;
        if (t.mine === undefined && !t.profile)
            return true;   // an older loomd: no owner info, everything shows
        return profileSel === "mine" ? !!t.mine : String(t.profile) === profileSel;
    }
    readonly property var shownTags: (Roon.tags || []).filter(t => ownerOk(t) && (filterText === "" || String(t.name || "").toLowerCase().indexOf(filterText.toLowerCase()) >= 0))
    function stateOf(t) {
        const s = staged[String(t.oid || "")];
        return s === true ? "all" : s === false ? "none" : t.checked ? "all" : t.partial ? "some" : "none";
    }
    function flip(t) {
        const k = String(t.oid || "");
        const now = stateOf(t);
        const want = now !== "all";
        const orig = t.checked ? "all" : t.partial ? "some" : "none";
        const s = Object.assign({}, staged);
        if ((want && orig === "all") || (!want && orig === "none")) delete s[k]; else s[k] = want;
        staged = s;
    }
    function save() {
        for (const k of Object.keys(staged))
            Roon.tagTarget(k, staged[k]);
        staged = ({});
        close();
    }
    onOpened: { staged = ({}); filterText = ""; filterField.text = ""; profileSel = "mine"; showShared = true; }

    title: "Manage tags"
    preferredWidth: Kirigami.Units.gridUnit * 22
    preferredHeight: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: { root.staged = ({}); root.close(); } },
        Kirigami.Action { text: "Save"; icon.name: "dialog-ok"; enabled: Object.keys(root.staged).length > 0; onTriggered: root.save() }
    ]

    ColumnLayout {
        spacing: 0
        Kirigami.SearchField {
            id: filterField
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            placeholderText: "Filter"
            onTextChanged: root.filterText = text.trim()
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.largeSpacing
            visible: root.profileChoices.length > 1 || (Roon.tags || []).some(t => t.shared)
            Controls.ComboBox {
                Layout.fillWidth: true
                visible: root.profileChoices.length > 1
                model: root.profileChoices
                textRole: "name"
                valueRole: "id"
                currentIndex: Math.max(0, root.profileChoices.findIndex(c => c.id === root.profileSel))
                onActivated: idx => root.profileSel = root.profileChoices[idx].id
            }
            Controls.Switch {
                text: "Shared Tags"
                checked: root.showShared
                onToggled: root.showShared = checked
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            visible: root.kind !== "queueAll"
            Controls.TextField {
                id: newTag
                Layout.fillWidth: true
                placeholderText: "New tag"
                onAccepted: root.create()
            }
            Controls.Button {
                text: "Create and add"
                icon.name: "list-add"
                enabled: newTag.text.trim() !== ""
                onClicked: root.create()
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.shownTags
            delegate: Controls.ItemDelegate {
                id: tg
                required property var modelData
                readonly property bool smart: modelData.editable === false
                readonly property string st: root.stateOf(modelData)
                Layout.fillWidth: true
                enabled: !smart
                onClicked: root.flip(modelData)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.CheckBox {
                        tristate: true
                        checkState: tg.st === "all" ? Qt.Checked : tg.st === "some" ? Qt.PartiallyChecked : Qt.Unchecked
                        checkable: false
                        enabled: !tg.smart
                        focusPolicy: Qt.NoFocus
                        onClicked: root.flip(tg.modelData)
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (tg.modelData.name || "") + (tg.smart ? " · smart" : "")
                        elide: Text.ElideRight
                    }
                    // Roon's mark: "All" when every item has the tag, "Some" when only some do.
                    Controls.Label {
                        visible: tg.st !== "none"
                        text: tg.st === "all" ? "All" : "Some"
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
        Controls.Label {
            visible: root.shownTags.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            color: Kirigami.Theme.disabledTextColor
            text: (Roon.tags || []).length === 0 ? "No tags yet. Name one above." : "No tags match."
        }
    }
}
