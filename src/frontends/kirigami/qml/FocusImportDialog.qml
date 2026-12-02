import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Import date dialog (menu_focus_added, LB-22): a heat map with one block per day of a year (the library's
// imports per day, stats.added, blue from #AAC0FE to #5456D2, a tooltip names the date), month labels Jan to Dec, the
// "Import date" heading, a button per year, "Added in the last" with its chips, a draggable start and end, and "Done".
// `column` is the "Added in the last" column: days [{date, count}], minDate, maxDate, values (Day, Week, ...).
SheetDialog {
    id: root
    property var column: ({})
    property var applied: []
    property int fromDay: 0
    property int toDay: 0
    property int shownYear: 0
    signal rangeChosen(string columnId, string id, string text, var extra)
    signal valueChosen(var column, var value)
    signal cleared(string columnId)

    function dayOf(iso) {
        const p = String(iso).split("-");
        return Math.floor(Date.UTC(+p[0], +p[1] - 1, +p[2]) / 86400000);
    }
    function isoOf(day) { return new Date(day * 86400000).toISOString().slice(0, 10); }
    function niceDate(day) { return Qt.formatDate(new Date(new Date(day * 86400000).getUTCFullYear(), new Date(day * 86400000).getUTCMonth(), new Date(day * 86400000).getUTCDate()), "d MMM yyyy"); }

    readonly property var days: column.days || []
    readonly property int minDay: dayOf(column.minDate || (days.length > 0 ? days[0].date : "2000-01-01"))
    readonly property int maxDay: Math.max(minDay + 1, dayOf(column.maxDate || (days.length > 0 ? days[days.length - 1].date : "2000-01-02")))
    readonly property var counts: {
        const m = {};
        for (const d of days) m[d.date] = d.count;
        return m;
    }
    readonly property int topCount: {
        let t = 1;
        for (const d of days) t = Math.max(t, d.count);
        return t;
    }
    readonly property var years: {
        const out = [];
        for (let y = new Date(minDay * 86400000).getUTCFullYear(); y <= new Date(maxDay * 86400000).getUTCFullYear(); y++)
            out.push(y);
        return out;
    }
    // The blocks of the shown year: x = week of the year, y = weekday, as Roon's calendar canvas lays them.
    readonly property var cells: {
        const out = [];
        if (shownYear === 0)
            return out;
        const jan1 = Date.UTC(shownYear, 0, 1);
        const lead = new Date(jan1).getUTCDay();
        const ndays = (Date.UTC(shownYear + 1, 0, 1) - jan1) / 86400000;
        for (let k = 0; k < ndays; k++) {
            const day = Math.floor(jan1 / 86400000) + k;
            const iso = isoOf(day);
            out.push({ day: day, iso: iso, count: counts[iso] || 0, week: Math.floor((k + lead) / 7), row: (k + lead) % 7 });
        }
        return out;
    }
    readonly property var monthStarts: {
        const out = [];
        if (shownYear === 0)
            return out;
        const lead = new Date(Date.UTC(shownYear, 0, 1)).getUTCDay();
        for (let m = 0; m < 12; m++) {
            const k = (Date.UTC(shownYear, m, 1) - Date.UTC(shownYear, 0, 1)) / 86400000;
            out.push({ name: Qt.locale().monthName(m, Locale.ShortFormat), week: Math.floor((k + lead) / 7) });
        }
        return out;
    }
    function heat(count) {
        if (count <= 0)
            return Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.07);
        return Qt.tint("#AAC0FE", Qt.rgba(0x54 / 255, 0x56 / 255, 0xD2 / 255, Math.sqrt(count / topCount)));
    }
    function prepare() {
        const cur = applied.find(f => f.column === "added" && String(f.id).indexOf("..") >= 0);
        const parts = cur ? String(cur.id).split("..") : [];
        fromDay = parts[0] ? dayOf(parts[0]) : minDay;
        toDay = parts[1] ? dayOf(parts[1]) : maxDay;
        shownYear = new Date(toDay * 86400000).getUTCFullYear();
    }

    title: column.dialogTitle || "Import date"
    preferredWidth: Kirigami.Units.gridUnit * 34
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [doneAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action {
        text: "Done"
        icon.name: "dialog-ok"
        onTriggered: {
            if (root.fromDay <= root.minDay && root.toDay >= root.maxDay) {
                root.cleared("added");
            } else {
                const a = root.isoOf(root.fromDay), b = root.isoOf(root.toDay);
                root.rangeChosen("added", a + ".." + b, "Added " + a + " to " + b, {});
            }
            root.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.Heading {
            level: 3
            text: "Import date"
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.bottomMargin: 0
        }

        // The year buttons.
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.years
                delegate: Controls.Button {
                    required property int modelData
                    text: modelData
                    checkable: true
                    checked: root.shownYear === modelData
                    onClicked: {
                        root.shownYear = modelData;
                        root.fromDay = Math.max(root.minDay, Math.floor(Date.UTC(modelData, 0, 1) / 86400000));
                        root.toDay = Math.min(root.maxDay, Math.floor(Date.UTC(modelData, 11, 31) / 86400000));
                    }
                }
            }
        }

        // The heat map: month labels over weeks of blocks.
        Item {
            id: map
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            readonly property real cell: Math.max(4, Math.floor((width - 6) / 54))
            Layout.preferredHeight: labelRow.height + cell * 7 + 4
            Item {
                id: labelRow
                height: Ui.smallFont.pixelSize > 0 ? Ui.smallFont.pixelSize * 1.6 : Kirigami.Units.gridUnit
                width: parent.width
                Repeater {
                    model: root.monthStarts
                    delegate: Controls.Label {
                        required property var modelData
                        x: modelData.week * map.cell
                        text: modelData.name
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            Repeater {
                model: root.cells
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool inside: modelData.day >= root.fromDay && modelData.day <= root.toDay
                    x: modelData.week * map.cell
                    y: labelRow.height + modelData.row * map.cell
                    width: map.cell - 1
                    height: map.cell - 1
                    radius: 1
                    color: root.heat(modelData.count)
                    opacity: inside ? 1 : 0.3
                    HoverHandler { id: hh }
                    Controls.ToolTip.visible: ClientOptions.tooltips && hh.hovered
                    Controls.ToolTip.text: root.niceDate(modelData.day) + (modelData.count > 0 ? ": " + modelData.count + (modelData.count === 1 ? " album" : " albums") : "")
                }
            }
        }

        // The draggable start and end.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Controls.Label { text: "From"; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { text: root.niceDate(root.fromDay); font.weight: Font.DemiBold }
                Item { Layout.fillWidth: true }
                Controls.Label { text: "To"; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { text: root.niceDate(root.toDay); font.weight: Font.DemiBold }
            }
            Controls.RangeSlider {
                Layout.fillWidth: true
                from: root.minDay
                to: root.maxDay
                stepSize: 1
                snapMode: Controls.RangeSlider.SnapAlways
                first.value: root.fromDay
                second.value: root.toDay
                first.onMoved: { root.fromDay = Math.round(first.value); root.shownYear = new Date(root.fromDay * 86400000).getUTCFullYear(); }
                second.onMoved: { root.toDay = Math.round(second.value); root.shownYear = new Date(root.toDay * 86400000).getUTCFullYear(); }
            }
        }

        // "Added in the last" with its chips.
        Controls.Label {
            text: "Added in the last"
            Layout.leftMargin: Kirigami.Units.largeSpacing
            font.weight: Font.DemiBold
        }
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.column.values || []
                delegate: Controls.Button {
                    required property var modelData
                    text: modelData.text
                    checkable: true
                    checked: root.applied.some(f => f.column === "added" && f.id === modelData.id)
                    onClicked: { root.valueChosen(root.column, modelData); root.close(); }
                }
            }
        }
    }
}
