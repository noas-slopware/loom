import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's remove objects picker (popup_remove_objects_picker): the title comes from the caller ("Remove credits", "Remove primary
// artist links"), a "Filter" box, rows with an avatar, title and subtitle, a tap marks a row for removal, "Done".
// items: [{ title, subtitle, image, el }]; done(els) hands back the elements that were marked.
SheetDialog {
    id: root
    property var items: []
    property var marked: ({})
    signal done(var els)
    readonly property string needle: filter.text.trim().toLowerCase()
    readonly property var visibleItems: items.map((it, i) => ({ i: i, it: it }))
        .filter(x => needle === "" || (x.it.title + " " + (x.it.subtitle || "")).toLowerCase().indexOf(needle) >= 0)

    function openFor(heading, list, already) {
        title = heading;
        items = list || [];
        const m = {};
        for (const i of already || [])
            m[i] = true;
        marked = m;
        filter.text = "";
        open();
    }
    function toggle(i) {
        const m = Object.assign({}, marked);
        if (m[i]) delete m[i]; else m[i] = true;
        marked = m;
    }

    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Done"
            icon.name: "dialog-ok-apply"
            onTriggered: { root.close(); root.done(root.items.filter((it, i) => !!root.marked[i]).map(it => it.el)); }
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.TextField { id: filter; Layout.fillWidth: true; placeholderText: "Filter" }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 18, Math.max(Kirigami.Units.gridUnit * 6, contentHeight))
            clip: true
            model: root.visibleItems
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                readonly property bool on: !!root.marked[modelData.i]
                width: ListView.view.width
                implicitHeight: Kirigami.Units.gridUnit * 3
                onClicked: root.toggle(modelData.i)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                        name: row.modelData.it.title
                        imageKey: row.modelData.it.image || ""
                        requestSize: 96
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.modelData.it.title
                            elide: Text.ElideRight
                            font.strikeout: row.on
                            opacity: row.on ? 0.55 : 1
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.it.subtitle
                            text: row.modelData.it.subtitle || ""
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: row.on ? "edit-undo" : "edit-delete"
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }
}
