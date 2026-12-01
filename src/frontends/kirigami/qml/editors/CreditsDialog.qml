import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// Roon's "Edit credits" (popup_edit_credits): "Sort by" Name / Role, the groups "Roon and file tag credits" and "Additional credits",
// a row (name + role) is toggled to remove it or put it back, "Add credit" (artist picker, then role picker), "Done".
// done(values) hands back the credit list the editor ends with: {performer: {id, name, ...}, role} elements.
SheetDialog {
    id: root
    property string noun: "album"
    property var rows: []                 // [{ el, group: "base" | "add", removed }]
    property string sortBy: "name"
    signal done(var values)
    signal addRequested()

    function openFor(original, current, what) {
        noun = what || "album";
        const out = [];
        for (const c of original || [])
            out.push({ el: c, group: "base", removed: U.indexOfElement("credits", current, c) < 0 });
        for (const c of current || [])
            if (U.indexOfElement("credits", original, c) < 0)
                out.push({ el: c, group: "add", removed: false });
        rows = out;
        sortBy = "name";
        open();
    }
    // Back from the artist and role pickers: a credit that was taken away comes back instead of being added twice.
    function addCredit(el) {
        const next = rows.slice();
        const at = next.findIndex(r => U.indexOfElement("credits", [r.el], el) === 0);
        if (at >= 0)
            next[at] = { el: next[at].el, group: next[at].group, removed: false };
        else
            next.push({ el: el, group: "add", removed: false });
        rows = next;
        open();
    }
    function toggle(r) {
        const i = rows.indexOf(r);
        if (i < 0)
            return;
        const next = rows.slice();
        next[i] = { el: r.el, group: r.group, removed: !r.removed };
        rows = next;
    }
    // What the view shows: a header line before each group, then its rows sorted.
    readonly property var shown: {
        const key = r => sortBy === "role" ? String(r.el.role || "") + "\u0000" + String(r.el.performer.name || "")
                                           : String(r.el.performer.name || "") + "\u0000" + String(r.el.role || "");
        const out = [];
        for (const g of ["base", "add"]) {
            const part = rows.filter(r => r.group === g);
            if (part.length === 0)
                continue;
            part.sort((a, b) => key(a).localeCompare(key(b)));
            out.push({ header: g === "base" ? "Roon and file tag credits" : "Additional credits" });
            for (const r of part)
                out.push({ row: r });
        }
        return out;
    }

    title: "Edit credits"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Add credit"; icon.name: "list-add"; onTriggered: root.addRequested() },
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok-apply"; onTriggered: { root.close(); root.done(root.rows.filter(r => !r.removed).map(r => r.el)); } }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Sort by"; color: Kirigami.Theme.disabledTextColor }
            Controls.Button {
                text: "Name"
                checkable: true
                autoExclusive: true
                checked: root.sortBy === "name"
                onClicked: root.sortBy = "name"
            }
            Controls.Button {
                text: "Role"
                checkable: true
                autoExclusive: true
                checked: root.sortBy === "role"
                onClicked: root.sortBy = "role"
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.rows.length === 0
            text: "No credits for this " + root.noun
            color: Kirigami.Theme.disabledTextColor
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 20, Math.max(Kirigami.Units.gridUnit * 6, contentHeight))
            visible: root.rows.length > 0
            clip: true
            model: root.shown
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Loader {
                id: item
                property var entry: modelData
                required property var modelData
                width: ListView.view.width
                sourceComponent: modelData.header !== undefined ? headerC : rowC
            }
        }
    }

    Component {
        id: headerC
        Kirigami.ListSectionHeader { label: parent.entry.header }
    }
    Component {
        id: rowC
        Controls.ItemDelegate {
            id: row
            readonly property var r: parent.entry.row
            onClicked: root.toggle(row.r)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    text: row.r.el.performer.name
                    elide: Text.ElideRight
                    font.strikeout: row.r.removed
                    opacity: row.r.removed ? 0.55 : 1
                }
                Controls.Label {
                    text: row.r.el.role
                    elide: Text.ElideRight
                    font.strikeout: row.r.removed
                    color: Kirigami.Theme.disabledTextColor
                    opacity: row.r.removed ? 0.55 : 1
                }
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: row.r.removed ? "edit-undo" : "edit-delete"
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }
    }
}
