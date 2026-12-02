import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's ordered pick lists (Languages for artist and album names, Editorial sources): the
// enabled ones on top in priority order (first = most wanted), the disabled ones below, sorted
// by name. Turning one on sends it to the end of the enabled ones, turning one off drops it into
// the sorted ones; the scroll position stays where it was. Every change is saved at once.
// With keepOne, the last enabled one stays on (Roon always needs a language).
SheetDialog {
    id: root
    property string intro
    property var source: []                    // [{ enabled, ... }] in Roon's saved order
    property bool keepOne: false
    property var labelOf: item => String(item.name || "")
    property var overlineOf: item => ""
    signal commit(var list)

    readonly property var shown: normalize(root.source || [])
    readonly property int onCount: {
        let n = 0;
        for (const x of root.source || []) if (x.enabled) ++n;
        return n;
    }

    function normalize(list) {
        const on = [], off = [];
        for (const x of list)
            (x.enabled ? on : off).push(x);
        off.sort((a, b) => root.labelOf(a).localeCompare(root.labelOf(b)));
        return on.concat(off);
    }
    // The list is rebuilt when the saved order comes back; the view then goes back to where it was.
    property real savedY: -1
    function restoreY() {
        if (root.savedY < 0)
            return;
        view.contentY = Math.min(root.savedY, Math.max(0, view.contentHeight - view.height));
        root.savedY = -1;
    }
    function save(list) {
        root.savedY = view.contentY;
        restoreTimer.restart();
        root.commit(root.normalize(list));
        Qt.callLater(root.restoreY);
    }
    Timer { id: restoreTimer; interval: 1500; onTriggered: root.savedY = -1 }
    function move(index, delta) {
        const l = root.shown.slice();
        const to = index + delta;
        if (to < 0 || to >= root.onCount)
            return;
        const it = l.splice(index, 1)[0];
        l.splice(to, 0, it);
        root.save(l);
    }
    function flip(index, on) {
        const l = root.shown.slice();
        const it = l.splice(index, 1)[0];
        l.push(Object.assign({}, it, { enabled: on }));
        root.save(l);
    }

    preferredWidth: Kirigami.Units.gridUnit * 26
    preferredHeight: Kirigami.Units.gridUnit * 32
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: root.intro
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Kirigami.Separator { Layout.fillWidth: true }
        ListView {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 22
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.shown
            onModelChanged: Qt.callLater(root.restoreY)
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                required property int index
                readonly property bool locked: root.keepOne && !!modelData.enabled && root.onCount <= 1
                readonly property string overline: root.overlineOf(modelData)
                width: ListView.view.width
                implicitHeight: Kirigami.Units.gridUnit * 2.8
                rightPadding: Kirigami.Units.gridUnit
                enabled: !locked
                onClicked: root.flip(index, !modelData.enabled)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        opacity: row.modelData.enabled ? 1 : 0.6
                        Controls.Label {
                            visible: row.overline !== ""
                            text: row.overline
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label { Layout.fillWidth: true; text: root.labelOf(row.modelData); elide: Text.ElideRight }
                    }
                    Controls.ToolButton {
                        visible: !!row.modelData.enabled
                        enabled: row.index > 0
                        icon.name: "go-up"
                        display: Controls.AbstractButton.IconOnly
                        text: "Move up"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: root.move(row.index, -1)
                    }
                    Controls.ToolButton {
                        visible: !!row.modelData.enabled
                        enabled: row.index < root.onCount - 1
                        icon.name: "go-down"
                        display: Controls.AbstractButton.IconOnly
                        text: "Move down"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: root.move(row.index, 1)
                    }
                    Controls.Switch {
                        checked: !!row.modelData.enabled
                        enabled: !row.locked
                        onToggled: root.flip(row.index, checked)
                    }
                }
            }
        }
    }
}
