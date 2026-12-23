import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// A wall of covers as wide as it is given, in the arrangement that fills its rows and uses the height best: some first
// covers big (`bigs` at most), tiles {month} as plain coloured squares between them, "+N" as the last one.
Item {
    id: root
    required property YearStyle st
    property var tiles: []
    property int more: 0
    property var moreImages: []            // covers behind "+N"
    property int bigs: 3
    property real maxHeight: 600
    property real maxCell: st.px(st.wide ? 150 : 120)
    property real gap: st.px(6)

    readonly property var all: more > 0 ? Array.from(tiles).concat([{ more: more, images: moreImages }]) : Array.from(tiles)
    // First free place for each tile, big ones two by two.
    function pack(n, cols, big) {
        const taken = {}, at = [];
        let rows = 0;
        for (let i = 0; i < n; i++) {
            const s = i < big ? 2 : 1;
            for (let c = 0; ; c++) {
                const x = c % cols, y = Math.floor(c / cols);
                if (x + s > cols)
                    continue;
                let free = true;
                for (let a = 0; a < s && free; a++)
                    for (let b = 0; b < s && free; b++)
                        free = !taken[(x + a) + "," + (y + b)];
                if (!free)
                    continue;
                for (let a = 0; a < s; a++)
                    for (let b = 0; b < s; b++)
                        taken[(x + a) + "," + (y + b)] = true;
                at.push({ x: x, y: y, s: s });
                rows = Math.max(rows, y + s);
                break;
            }
        }
        return { at: at, rows: rows, cols: cols, holes: cols * rows - (n + 3 * big) };
    }
    readonly property var plan: {
        const n = all.length;
        if (!n || width <= 0)
            return { at: [], rows: 0, cols: 1, cell: 0 };
        let best = null;
        for (let cols = 2; cols <= Math.max(2, Math.min(14, n + 2 * bigs)); cols++) {
            for (let b = 0; b <= Math.min(bigs, Math.max(0, n - 2)); b++) {
                if (cols < 3 && b > 1)
                    continue;
                const p = pack(n, cols, b);
                const cell = Math.min(maxCell, (width - (cols - 1) * gap) / cols, (maxHeight - (p.rows - 1) * gap) / p.rows);
                // Bigger covers are better, a wall narrower than its column and an open corner are worse.
                const used = cols * cell + (cols - 1) * gap;
                const score = cell * cell * (n + 3 * b) * (p.holes === 0 ? 1 : 0.72) * (st.wide ? 0.6 + 0.4 * used / width : Math.pow(used / width, 3)) * (b > 0 ? 1.15 : 1);
                if (!best || score > best.score)
                    best = { at: p.at, rows: p.rows, cols: cols, cell: Math.floor(cell), score: score };
            }
        }
        return best;
    }
    implicitHeight: plan.rows ? plan.rows * plan.cell + (plan.rows - 1) * gap : 0
    readonly property real usedWidth: plan.cols * plan.cell + (plan.cols - 1) * gap
    visible: all.length > 0

    Repeater {
        model: root.plan.at.length
        delegate: Item {
            id: tile
            required property int index
            readonly property var place: root.plan.at[index] || { x: 0, y: 0, s: 1 }
            readonly property var it: root.all[index] || ({})
            readonly property bool plainTile: !!it.month || !!it.more
            x: place.x * (root.plan.cell + root.gap)
            y: place.y * (root.plan.cell + root.gap)
            width: place.s * root.plan.cell + (place.s - 1) * root.gap
            height: width
            Loader {
                active: !tile.plainTile
                anchors.fill: parent
                sourceComponent: YearCover {
                    st: root.st
                    album: tile.it
                    side: tile.width
                    caption: false
                    shadow: false
                    dimmed: tile.it.played === false
                }
            }
            // An album of the artist the page names.
            Rectangle {
                visible: tile.it.lead === true
                anchors.fill: parent
                anchors.margins: -root.gap / 2
                color: "transparent"
                radius: root.st.radius + root.gap / 2
                border.width: Math.max(2, root.gap / 2)
                border.color: root.st.accent
            }
            Rectangle {
                visible: tile.plainTile
                anchors.fill: parent
                radius: root.st.radius
                color: tile.it.more ? root.st.accent : root.st.mix(root.st.base, root.st.accent, 0.24)
                Grid {
                    anchors.fill: parent
                    columns: 2
                    opacity: 0.3
                    visible: (tile.it.images || []).length === 4
                    Repeater {
                        model: parent.visible ? tile.it.images : []
                        delegate: YearCover { required property string modelData; st: root.st; album: ({ image: modelData }); side: tile.width / 2; caption: false; shadow: false }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    text: tile.it.more ? "+" + Number(tile.it.more).toLocaleString(Qt.locale("en_US"), "f", 0) : tile.it.month || ""
                    font.pixelSize: Math.max(9, tile.width * (text.length > 4 ? 0.22 : 0.28))
                    font.weight: Font.Bold
                    color: tile.it.more ? root.st.ink : root.st.accent
                }
            }
            HoverHandler { id: hover; enabled: !root.st.card && !tile.plainTile }
            Controls.ToolTip.visible: ClientOptions.tooltips && hover.hovered && !!tile.it.title
            Controls.ToolTip.text: [tile.it.title, tile.it.artist].filter(x => !!x).join("\n")
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
