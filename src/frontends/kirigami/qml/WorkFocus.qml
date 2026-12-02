import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The Focus panel of a detail page's browser (DT-97, DT-131), Roon's: the Focus toggle, the applied values as
// chips ("+ Cello" flips to leave out, the cross takes it off) and the panel of columns under them, with the
// minifocus list dialog for View more. The page owns the view (Roon.setWorkView): this only reads
// `view.focus` / `view.modes` and asks for a change through changeRequested({focus, modes}).
ColumnLayout {
    id: root
    property var columns: []          // work.focus: [{id, title, mode?, multi, values, all, more}]
    property var view: ({})           // work.view: {focus, modes, ...}
    property bool open: false
    signal changeRequested(var delta)

    readonly property var applied: view.focus || []
    readonly property var modes: view.modes || ({})
    spacing: Kirigami.Units.smallSpacing

    function changeFocus(f) { root.changeRequested({ focus: f }); }
    function toggleValue(col, val) {
        const f = applied.slice();
        const at = f.findIndex(x => x.column === col.id && x.id === val.id);
        if (at >= 0)
            f.splice(at, 1);
        else
            f.push({ column: col.id, id: val.id, text: val.text || "", exclude: false });
        changeFocus(f);
    }
    // Screenshot hooks.
    function shotMore(id) {
        open = true;
        const c = columns.find(x => x.id === (id || "")) || columns.find(x => !!x.more);
        if (c)
            showMore(c);
    }
    function shotApply(id) {
        open = true;
        const c = columns.find(x => (x.values || []).length > 0 && (!id || x.id === id)) || columns[0];
        if (c && (c.values || []).length > 0)
            toggleValue(c, c.values[0]);
    }
    function showMore(column) {
        moreLoader.active = true;
        moreLoader.item.column = column;
        moreLoader.item.open();
    }

    Loader {
        id: moreLoader
        active: false
        sourceComponent: FocusMoreDialog {
            applied: root.applied
            modes: root.modes
            onValueClicked: (column, value) => root.toggleValue(column, value)
            onModeChosen: (column, mode) => {
                const m = Object.assign({}, root.modes);
                m[column] = mode;
                root.changeRequested({ modes: m });
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.ToolButton {
            icon.name: root.open ? "arrow-down" : "arrow-right"
            text: "Focus"
            display: Controls.AbstractButton.TextBesideIcon
            checkable: true
            checked: root.open
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Focus (Ctrl+G)"
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.open = !root.open
            Shortcut { sequence: "Ctrl+G"; enabled: root.visible; onActivated: root.open = !root.open }
        }
        Repeater {
            model: root.applied
            delegate: FocusChip {
                required property var modelData
                required property int index
                text: modelData.text || ""
                exclude: !!modelData.exclude
                onToggled: {
                    const f = root.applied.slice();
                    f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                    root.changeFocus(f);
                }
                onRemoved: {
                    const f = root.applied.slice();
                    f.splice(index, 1);
                    root.changeFocus(f);
                }
            }
        }
    }
    Loader {
        Layout.fillWidth: true
        active: root.open
        visible: active
        sourceComponent: FocusPanel {
            columns: root.columns
            applied: root.applied
            modes: root.modes
            onValueClicked: (column, value) => root.toggleValue(column, value)
            onMoreClicked: column => root.showMore(column)
            onModeChosen: (column, mode) => {
                const m = Object.assign({}, root.modes);
                m[column] = mode;
                root.changeRequested({ modes: m });
            }
        }
    }
}
