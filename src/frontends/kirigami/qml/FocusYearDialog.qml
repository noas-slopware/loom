import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Year dialog (menu_focus_year, LB-16): a histogram of the albums per year (stats.years) with two draggable
// handles, the years shown on the handles and ‹ › buttons that step the minimum and the maximum, and "Done".
// `column` is the Release date column with `years: [{year, count}]` (loomd's focusColumns).
SheetDialog {
    id: root
    property var column: ({})
    property var applied: []
    property int lo: 0
    property int hi: 0
    signal rangeChosen(string columnId, string id, string text, var extra)
    signal cleared(string columnId)

    readonly property var raw: column.years || []
    readonly property int minYear: raw.length > 0 ? raw[0].year : 0
    readonly property int maxYear: raw.length > 0 ? raw[raw.length - 1].year : 0
    // One bar per year, years with no albums are zero.
    readonly property var bars: {
        const m = {};
        let top = 0;
        for (const y of raw) { m[y.year] = y.count; top = Math.max(top, y.count); }
        const out = [];
        for (let y = minYear; y <= maxYear; y++)
            out.push({ year: y, count: m[y] || 0 });
        return { list: out, top: Math.max(1, top) };
    }

    function stepLo(d) { lo = Math.max(minYear, Math.min(hi, lo + d)); }
    function stepHi(d) { hi = Math.min(maxYear, Math.max(lo, hi + d)); }
    // Called by the browser bar before open(): start from what is applied (a decade, or an earlier range).
    function prepare() {
        const f = applied.find(x => x.column === "decade");
        if (f && (f.min || f.max)) {
            lo = Math.max(minYear, f.min || minYear);
            hi = Math.min(maxYear, f.max || maxYear);
        } else if (f) {
            const y = parseInt(f.id) || minYear;
            lo = Math.max(minYear, y);
            hi = Math.min(maxYear, y + 9);
        } else {
            lo = minYear;
            hi = maxYear;
        }
    }

    title: column.dialogTitle || "Year"
    preferredWidth: Kirigami.Units.gridUnit * 30
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [doneAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action {
        text: "Done"
        icon.name: "dialog-ok"
        onTriggered: {
            if (root.lo <= root.minYear && root.hi >= root.maxYear)
                root.cleared("decade");
            else
                root.rangeChosen("decade", String(root.lo), root.lo === root.hi ? String(root.lo) : root.lo + "–" + root.hi, { min: root.lo, max: root.hi });
            root.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // The years at the handles, each with Roon's step arrows.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Controls.ToolButton {
                icon.name: "go-previous"; text: "Earlier minimum"; display: Controls.AbstractButton.IconOnly
                enabled: root.lo > root.minYear
                onClicked: root.stepLo(-1)
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
            Kirigami.Heading {
                level: 2
                text: root.lo
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
            }
            Controls.ToolButton {
                icon.name: "go-next"; text: "Later minimum"; display: Controls.AbstractButton.IconOnly
                enabled: root.lo < root.hi
                onClicked: root.stepLo(1)
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
            Item { Layout.fillWidth: true }
            Controls.ToolButton {
                icon.name: "go-previous"; text: "Earlier maximum"; display: Controls.AbstractButton.IconOnly
                enabled: root.hi > root.lo
                onClicked: root.stepHi(-1)
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
            Kirigami.Heading {
                level: 2
                text: root.hi
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
            }
            Controls.ToolButton {
                icon.name: "go-next"; text: "Later maximum"; display: Controls.AbstractButton.IconOnly
                enabled: root.hi < root.maxYear
                onClicked: root.stepHi(1)
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
            }
        }

        // The histogram.
        Item {
            id: hist
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing + Kirigami.Units.gridUnit * 0.5
            Layout.rightMargin: Layout.leftMargin
            Layout.preferredHeight: Kirigami.Units.gridUnit * 8
            readonly property real bw: root.bars.list.length > 0 ? width / root.bars.list.length : 0
            Repeater {
                model: root.bars.list
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool inRange: modelData.year >= root.lo && modelData.year <= root.hi
                    x: (modelData.year - root.minYear) * hist.bw
                    width: Math.max(1, hist.bw - 1)
                    height: modelData.count > 0 ? Math.max(2, hist.height * modelData.count / root.bars.top) : 0
                    y: hist.height - height
                    radius: 1
                    color: inRange ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.22)
                    HoverHandler { id: hh }
                    Controls.ToolTip.visible: ClientOptions.tooltips && hh.hovered
                    Controls.ToolTip.text: modelData.year + ": " + modelData.count + (modelData.count === 1 ? " album" : " albums")
                }
            }
        }
        Controls.RangeSlider {
            id: slider
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Layout.leftMargin
            from: root.minYear
            to: Math.max(root.minYear + 1, root.maxYear)
            stepSize: 1
            snapMode: Controls.RangeSlider.SnapAlways
            first.value: root.lo
            second.value: root.hi
            first.onMoved: root.lo = Math.round(first.value)
            second.onMoved: root.hi = Math.round(second.value)
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Layout.leftMargin
            Controls.Label { text: root.minYear; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Item { Layout.fillWidth: true }
            Controls.Label { text: root.maxYear; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        }
    }
}
