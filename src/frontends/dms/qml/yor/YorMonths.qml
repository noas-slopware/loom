import QtQuick
import Loom
import "Yor.js" as Y

// The year as small months, the days with music lit.
Grid {
    id: root
    property var k
    property var calendar: ({})
    property real w: 400
    readonly property var list: Y.months(calendar, Qt.locale().firstDayOfWeek % 7)
    readonly property real gap: k.s(k.pick(26, 14))
    readonly property real cell: ((w - gap * (columns - 1)) / columns) / 7
    columns: Math.min(k.card && !k.feed ? 3 : 4, Math.max(1, list.length))
    columnSpacing: gap
    rowSpacing: k.s(k.pick(20, 12))
    Accessible.role: Accessible.Graphic
    Accessible.name: "The days with music"
    Repeater {
        model: root.list
        delegate: Column {
            id: month
            required property var modelData
            spacing: root.k.s(4)
            YorText { k: root.k; px: root.k.pick(15, 12); strong: true; quiet: true; value: month.modelData.name }
            Item {
                width: root.cell * 7
                height: root.cell * 6
                Repeater {
                    model: month.modelData.days
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        readonly property int slot: index + month.modelData.blanks
                        readonly property bool lit: modelData === true
                        x: (slot % 7) * root.cell + (root.cell - width) / 2
                        y: Math.floor(slot / 7) * root.cell + (root.cell - height) / 2
                        width: root.cell * (lit ? 0.82 : 0.3)
                        height: width
                        radius: width / 2
                        color: root.k.c.accent
                        opacity: lit ? 1 : modelData === null ? 0.18 : 0.45
                    }
                }
            }
        }
    }
}
