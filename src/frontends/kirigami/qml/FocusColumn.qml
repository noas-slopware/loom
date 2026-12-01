import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One column of Roon's Focus (survey N4), drawn the same in the panel and in the mini-focus dialog: an uppercase header
// (its menu: Pin where the panel pins, Match all / Match any where Roon has it), up to six "name (count)" rows, Roon's own
// empty line ("No Storage locations", "Nothing to show", "None available") when there is nothing, and View more.
// `disp` is an entry of FocusLayout.display. A number row (kind "range": Track count, Album count ...) is a link that shows
// the range now applied ("All", "≤ N", "N+", "N - M") and opens the number popup.
ColumnLayout {
    id: col
    property var disp: ({})
    property var applied: []
    property var modes: ({})
    property bool pinnable: false
    property bool pinned: false
    signal valueClicked(var column, var value)
    signal moreClicked(var column)
    signal modeChosen(string column, string mode)
    signal pinToggled

    spacing: 0
    readonly property bool hasMenu: pinnable || !!disp.multi

    function modeOf(id) { return col.modes[id] || (id === "labels" ? "any" : "all"); }
    function isApplied(colId, v) { return col.applied.some(f => f.column === colId && f.id === v.id); }
    // "All" / "≤ N" / "N+" / "N - M" for a number row.
    function rangeState(id) {
        const f = col.applied.find(x => x.column === id);
        const lo = f ? (f.min || 0) : 0, hi = f ? (f.max || 0) : 0;
        if (lo > 0 && hi > 0) return lo + " - " + hi;
        if (hi > 0) return "≤ " + hi;
        if (lo > 0) return lo + "+";
        return "All";
    }

    Controls.ToolButton {
        id: head
        Layout.fillWidth: true
        leftPadding: Kirigami.Units.smallSpacing
        down: colMenu.visible
        enabled: col.hasMenu
        Accessible.role: col.hasMenu ? Accessible.ButtonMenu : Accessible.StaticText
        onClicked: colMenu.popup(head, 0, head.height)
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                visible: col.pinned
                source: "pin"
                color: Kirigami.Theme.highlightColor
                isMask: true
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
            Controls.Label {
                Layout.fillWidth: true
                text: (col.disp.title || "").toUpperCase()
                elide: Text.ElideRight
                font.pointSize: Ui.smallFont.pointSize
                font.weight: Font.Bold
                font.letterSpacing: 0.8
                color: Kirigami.Theme.disabledTextColor
            }
            Kirigami.Icon {
                visible: !!col.disp.multi
                source: col.modeOf(col.disp.id) === "any" ? "merge" : "view-list-details"
                color: Kirigami.Theme.disabledTextColor
                isMask: true
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
            Kirigami.Icon {
                visible: col.hasMenu
                source: "arrow-down"
                color: Kirigami.Theme.disabledTextColor
                isMask: true
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Layout.preferredWidth
            }
        }
        SheetMenu {
            id: colMenu
            Controls.MenuItem {
                visible: col.pinnable
                height: visible ? implicitHeight : 0
                text: col.pinned ? "Unpin" : "Pin"
                icon.name: "pin"
                onTriggered: col.pinToggled()
            }
            Controls.MenuSeparator { visible: col.pinnable && !!col.disp.multi }
            Controls.MenuItem {
                visible: !!col.disp.multi
                height: visible ? implicitHeight : 0
                text: "Match all"
                checkable: true
                checked: col.modeOf(col.disp.id) === "all"
                onTriggered: col.modeChosen(col.disp.id, "all")
            }
            Controls.MenuItem {
                visible: !!col.disp.multi
                height: visible ? implicitHeight : 0
                text: "Match any"
                checkable: true
                checked: col.modeOf(col.disp.id) === "any"
                onTriggered: col.modeChosen(col.disp.id, "any")
            }
        }
    }

    Repeater {
        model: col.disp.rows || []
        delegate: Controls.ItemDelegate {
            id: valueRow
            required property var modelData
            readonly property bool isRange: modelData.value.kind === "range"
            readonly property bool on: isRange ? col.rangeState(modelData.value.id) !== "All" : col.isApplied(modelData.column.id, modelData.value)
            Layout.fillWidth: true
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.smallSpacing
            enabled: !modelData.value.disabled
            highlighted: on
            onClicked: col.valueClicked(modelData.column, modelData.value)
            contentItem: Controls.Label {
                text: valueRow.isRange
                      ? String(valueRow.modelData.value.text || "").replace(/…$/, "") + "  " + col.rangeState(valueRow.modelData.value.id)
                      : (valueRow.modelData.value.text || "") + (valueRow.modelData.value.count !== undefined && valueRow.modelData.value.count >= 0 ? " (" + valueRow.modelData.value.count + ")" : "")
                elide: Text.ElideRight
                font.weight: valueRow.on ? Font.Bold : Font.Normal
                color: valueRow.on ? Kirigami.Theme.highlightedTextColor : (valueRow.enabled ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor)
            }
        }
    }
    Controls.Label {
        visible: (col.disp.rows || []).length === 0 && !!col.disp.empty
        Layout.fillWidth: true
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.topMargin: Kirigami.Units.smallSpacing
        text: col.disp.empty || ""
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.WordWrap
    }
    Controls.ToolButton {
        visible: !!col.disp.moreColumn
        text: "View more"
        flat: true
        font.weight: Font.DemiBold
        Layout.alignment: Qt.AlignLeft
        onClicked: col.moreClicked(col.disp.moreColumn)
    }
}
