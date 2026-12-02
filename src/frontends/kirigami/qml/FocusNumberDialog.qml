import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's number popup (menu_focus_inspector_number, LB-28): titled "Track count" / "Disc count" / "Album count" /
// "Recording count", a minimum input, "-", a maximum input and a close link on each (focus.cartitem_clear_min / _clear_max).
// The values clamp to the range the library has (stats.track_counts, media_counts, album_counts, performance_counts).
SheetDialog {
    id: root
    property string columnId: ""
    property int lowest: 1
    property int highest: 50
    property int lo: 0              // 0 = no minimum
    property int hi: 0              // 0 = no maximum
    signal rangeChosen(string columnId, string id, string text, var extra)
    signal cleared(string columnId)

    function openFor(colId, name, minV, maxV, curMin, curMax) {
        columnId = colId;
        title = name;
        lowest = minV;
        highest = Math.max(minV, maxV);
        lo = curMin > 0 ? Math.max(lowest, Math.min(highest, curMin)) : 0;
        hi = curMax > 0 ? Math.max(lowest, Math.min(highest, curMax)) : 0;
        minField.text = lo > 0 ? String(lo) : "";
        maxField.text = hi > 0 ? String(hi) : "";
        open();
    }
    function clamp(v) { return Math.max(lowest, Math.min(highest, v)); }

    preferredWidth: Kirigami.Units.gridUnit * 20
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [doneAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action {
        text: "Done"
        icon.name: "dialog-ok"
        onTriggered: {
            if (root.lo > 0 && root.hi > 0 && root.hi < root.lo) {
                const t = root.lo;
                root.lo = root.hi;
                root.hi = t;
            }
            if (root.lo === 0 && root.hi === 0) {
                root.cleared(root.columnId);
            } else {
                const state = root.lo > 0 && root.hi > 0 ? root.lo + " - " + root.hi : root.hi > 0 ? "≤ " + root.hi : root.lo + "+";
                root.rangeChosen(root.columnId, root.columnId, root.title + ": " + state, { min: root.lo, max: root.hi });
            }
            root.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.TextField {
                id: minField
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                placeholderText: String(root.lowest)
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 0; top: 999999 }
                horizontalAlignment: TextInput.AlignHCenter
                onEditingFinished: {
                    const v = parseInt(text);
                    root.lo = isNaN(v) || v <= 0 ? 0 : root.clamp(v);
                    text = root.lo > 0 ? String(root.lo) : "";
                }
                onAccepted: root.doneAction.trigger()
            }
            Controls.ToolButton {
                icon.name: "edit-clear"
                text: "Clear minimum"
                display: Controls.AbstractButton.IconOnly
                enabled: minField.text !== ""
                onClicked: { minField.text = ""; root.lo = 0; }
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
            Controls.Label { text: "-" }
            Controls.TextField {
                id: maxField
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                placeholderText: String(root.highest)
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 0; top: 999999 }
                horizontalAlignment: TextInput.AlignHCenter
                onEditingFinished: {
                    const v = parseInt(text);
                    root.hi = isNaN(v) || v <= 0 ? 0 : root.clamp(v);
                    text = root.hi > 0 ? String(root.hi) : "";
                }
                onAccepted: root.doneAction.trigger()
            }
            Controls.ToolButton {
                icon.name: "edit-clear"
                text: "Clear maximum"
                display: Controls.AbstractButton.IconOnly
                enabled: maxField.text !== ""
                onClicked: { maxField.text = ""; root.hi = 0; }
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            text: "The library has " + root.lowest + " to " + root.highest + "."
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
    }
}
