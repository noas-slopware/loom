import QtQuick
import Loom

// Roon's sort dropdowns ("Recordings by popularity ▾"): titled groups of choices (VIEW, SORT BY) and toggles under a
// divider ("Only complete recordings"). The current choice has an arrow for its direction; choosing it again flips it.
// sections: [{ id, title, options: [{ text, value, selected, ascending }] }]; toggles: [{ text, value, checked }].
ActionMenu {
    id: root
    property var sections: []
    property var toggles: []
    signal chosen(string section, string value)
    signal toggled(string value)

    items: {
        const out = [];
        sections.forEach((s, i) => {
            out.push({ header: true, text: s.title });
            for (const o of s.options)
                out.push({ text: o.text, checked: !!o.selected, action: i + ":" + o.value,
                           trailingIcon: o.selected && o.ascending !== undefined ? (o.ascending ? "arrow_upward" : "arrow_downward") : "" });
        });
        if (toggles.length)
            out.push({ separator: true });
        for (const t of toggles)
            out.push({ text: t.text, checked: !!t.checked, action: "toggle:" + t.value });
        return out;
    }
    onTriggered: action => {
        const at = action.indexOf(":"), group = action.slice(0, at), value = action.slice(at + 1);
        if (group === "toggle")
            root.toggled(value);
        else
            root.chosen(sections[Number(group)].id || sections[Number(group)].title, value);
    }
}
