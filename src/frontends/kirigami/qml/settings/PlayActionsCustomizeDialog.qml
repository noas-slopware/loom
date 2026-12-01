import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `menu_customize_play_buttons` for one kind: a switch per valid action, a drag handle to reorder, the first
// row labelled "One click action", "Reset to default". Every change is saved at once (PlayActions.set).
SheetDialog {
    id: root
    property string categoryId: ""
    readonly property var cat: PlayActions.category(root.categoryId) || ({})
    // The rows: the user's actions first (switched on, in their order), then the other valid ones (off).
    ListModel { id: rows }

    function build(items) {
        rows.clear();
        const valid = root.cat.valid || [];
        const on = items.filter(h => valid.indexOf(h) >= 0);
        for (const h of on)
            rows.append({ how: h, on: true });
        for (const h of valid)
            if (on.indexOf(h) < 0)
                rows.append({ how: h, on: false });
    }
    function openFor(id) {
        root.categoryId = id;
        build(PlayActions.items(id));
        open();
    }
    function save() {
        const l = [];
        for (let i = 0; i < rows.count; ++i)
            if (rows.get(i).on)
                l.push(rows.get(i).how);
        PlayActions.set(root.categoryId, l);
    }
    function firstOn() {
        for (let i = 0; i < rows.count; ++i)
            if (rows.get(i).on)
                return i;
        return -1;
    }

    title: root.cat.name || "Play actions"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Reset to default"
            icon.name: "edit-undo"
            onTriggered: { root.build(root.cat.defaults || []); PlayActions.reset(root.categoryId); }
        },
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    ListView {
        id: view
        implicitHeight: contentHeight
        implicitWidth: Kirigami.Units.gridUnit * 22
        interactive: false
        model: rows
        delegate: Controls.ItemDelegate {
            id: row
            required property string how
            required property bool on
            required property int index
            width: ListView.view.width
            implicitHeight: Kirigami.Units.gridUnit * 3
            hoverEnabled: false
            down: false
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Item {
                    id: handleBox
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Layout.preferredWidth
                    opacity: row.on ? 1 : 0.35
                    Kirigami.Icon { anchors.fill: parent; source: "handle-sort" }
                    MouseArea {
                        id: handle
                        anchors.fill: parent
                        enabled: row.on
                        cursorShape: Qt.SizeVerCursor
                        // The row under the pointer is where this one goes; only switched-on rows reorder.
                        onPositionChanged: mouse => {
                            if (!pressed)
                                return;
                            const y = handle.mapToItem(view, mouse.x, mouse.y).y;
                            let lastOn = -1;
                            for (let i = 0; i < rows.count; ++i)
                                if (rows.get(i).on) lastOn = i;
                            const to = Math.max(0, Math.min(lastOn, Math.floor(y / row.height)));
                            if (to !== row.index)
                                rows.move(row.index, to, 1);
                        }
                        onReleased: root.save()
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    opacity: row.on ? 1 : 0.6
                    Controls.Label {
                        visible: row.on && row.index === root.firstOn()
                        text: "One click action"
                        font: Ui.smallFont
                        color: Kirigami.Theme.linkColor
                    }
                    Controls.Label { Layout.fillWidth: true; text: PlayActions.label(row.how); elide: Text.ElideRight }
                }
                Controls.Switch {
                    checked: row.on
                    onToggled: {
                        rows.setProperty(row.index, "on", checked);
                        // A row switched on joins the end of the switched-on ones; one switched off drops below them.
                        let lastOn = -1;
                        for (let i = 0; i < rows.count; ++i)
                            if (rows.get(i).on && i !== row.index) lastOn = i;
                        if (checked)
                            rows.move(row.index, Math.min(rows.count - 1, lastOn + 1), 1);
                        else
                            rows.move(row.index, lastOn + 1 > row.index ? lastOn : lastOn + 1, 1);
                        root.save();
                    }
                }
            }
        }
    }
}
