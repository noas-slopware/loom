import QtQuick
import LoomKirigami

// Days with music, lit in the page's colour. `calendar` is {from, through, played: ["2026-01-03", ...]}, the year as twelve
// small months, or {year, month, played: [1, 2, ...]}, one month with its day numbers.
Item {
    id: root
    required property YearStyle st
    property var calendar: ({})
    readonly property bool oneMonth: (calendar.month || 0) > 0
    readonly property int year: oneMonth ? calendar.year : Number(String(calendar.through || "").slice(0, 4))
    readonly property var names: ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"]
    readonly property int firstDay: Qt.locale().firstDayOfWeek % 7
    readonly property var letters: ["S", "M", "T", "W", "T", "F", "S"]
    readonly property var lit: {
        const out = {}, p = calendar.played || [];
        for (let i = 0; i < p.length; i++)
            out[oneMonth ? p[i] : String(p[i])] = true;
        return out;
    }
    property int columns: 4
    readonly property real monthGap: st.px(st.wide ? 22 : 14)
    readonly property real monthW: oneMonth ? width : (width - (columns - 1) * monthGap) / columns
    readonly property real pitch: monthW / 7
    readonly property real headH: oneMonth ? pitch * 0.7 : Math.max(st.px(18), st.small * 1.5)
    readonly property real monthH: headH + 6 * pitch
    readonly property int oneRows: oneMonth ? Math.ceil((offset(calendar.month) + new Date(year, calendar.month, 0).getDate()) / 7) : 0
    visible: year > 0
    implicitHeight: oneMonth ? headH + oneRows * pitch : Math.ceil(12 / columns) * monthH + (Math.ceil(12 / columns) - 1) * st.px(10)
    Accessible.role: Accessible.Graphic
    Accessible.name: (calendar.played || []).length + " days with music"

    function offset(month) { return (new Date(year, month - 1, 1).getDay() - firstDay + 7) % 7; }
    function iso(m, d) { return year + "-" + (m < 10 ? "0" : "") + m + "-" + (d < 10 ? "0" : "") + d; }

    // Weekday letters over a single month
    Repeater {
        model: root.oneMonth ? 7 : 0
        delegate: Text {
            required property int index
            x: index * root.pitch
            width: root.pitch
            horizontalAlignment: Text.AlignHCenter
            text: root.letters[(index + root.firstDay) % 7]
            font.pixelSize: root.st.small
            font.weight: Font.DemiBold
            color: root.st.dim
        }
    }
    Repeater {
        model: root.oneMonth ? [root.calendar.month] : [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12]
        delegate: Item {
            id: mon
            required property int modelData
            required property int index
            readonly property int off: root.offset(modelData)
            x: (index % root.columns) * (root.monthW + root.monthGap)
            y: Math.floor(index / root.columns) * (root.monthH + root.st.px(10))
            width: root.monthW
            height: root.monthH
            Text {
                visible: !root.oneMonth
                x: root.pitch * 0.12
                text: root.names[mon.modelData - 1]
                font.pixelSize: root.st.small
                font.weight: Font.DemiBold
                color: root.st.dim
            }
            Repeater {
                model: new Date(root.year, mon.modelData, 0).getDate()
                delegate: Rectangle {
                    required property int index
                    readonly property string day: root.oneMonth ? "" : root.iso(mon.modelData, index + 1)
                    readonly property bool on: root.lit[root.oneMonth ? index + 1 : day] === true
                    // Days before the first one with music or after the last: the year had not got there.
                    readonly property bool outside: !root.oneMonth && (day < String(root.calendar.from) || day > String(root.calendar.through))
                    x: ((index + mon.off) % 7) * root.pitch + (root.pitch - width) / 2
                    y: root.headH + Math.floor((index + mon.off) / 7) * root.pitch + (root.pitch - height) / 2
                    width: root.pitch * (root.oneMonth ? 0.86 : 0.78)
                    height: width
                    radius: root.oneMonth ? width / 2 : width * 0.28
                    color: on ? root.st.accent : root.st.faint
                    opacity: outside ? 0.45 : 1
                    Text {
                        visible: root.oneMonth
                        anchors.centerIn: parent
                        text: parent.index + 1
                        font.pixelSize: Math.round(parent.width * 0.42)
                        font.weight: parent.on ? Font.Bold : Font.Normal
                        color: parent.on ? root.st.ink : root.st.dim
                    }
                }
            }
        }
    }
}
