import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's view/sort button: a flat button naming the current choice (with its direction arrow) that
// opens a menu of sections (VIEW, SORT BY) of choices and, after them, on/off options.
// sections: [{ title, id, options: [{ text, value, selected, ascending? }] }]; toggles: [{ text, value, checked }].
// chosen(section, value) / optionToggled(value). Choosing the current sort again is the page's flip.
Controls.ToolButton {
    id: root
    property var sections: []
    property var toggles: []
    property bool ascending: false
    property bool showDirection: false
    signal chosen(string section, var value)
    signal optionToggled(var value)

    readonly property var entries: {
        const out = [];
        for (const s of sections || []) {
            out.push({ kind: "header", text: s.title });
            for (const o of s.options || [])
                out.push({ kind: "option", section: s.id, text: o.text, value: o.value, selected: !!o.selected, ascending: o.ascending });
        }
        if ((toggles || []).length > 0)
            out.push({ kind: "header", text: "OPTIONS" });
        for (const t of toggles || [])
            out.push({ kind: "toggle", text: t.text, value: t.value, selected: !!t.checked });
        return out;
    }

    icon.name: showDirection ? (ascending ? "view-sort-ascending" : "view-sort-descending") : "view-sort"
    display: Controls.AbstractButton.TextBesideIcon
    down: menu.visible
    Accessible.role: Accessible.ButtonMenu
    onClicked: menu.popup(root, 0, root.height)

    SheetMenu {
        id: menu
        Repeater {
            model: root.entries
            delegate: Controls.MenuItem {
                required property var modelData
                text: modelData.text
                enabled: modelData.kind !== "header"
                checkable: modelData.kind !== "header"
                checked: modelData.kind !== "header" && modelData.selected
                font.bold: modelData.kind === "header"
                icon.name: modelData.kind === "option" && modelData.selected && modelData.ascending !== undefined
                           ? (modelData.ascending ? "view-sort-ascending" : "view-sort-descending") : ""
                onTriggered: {
                    if (modelData.kind === "option")
                        root.chosen(modelData.section, modelData.value);
                    else if (modelData.kind === "toggle")
                        root.optionToggled(modelData.value);
                }
            }
        }
    }
}
