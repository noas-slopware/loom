import QtQuick
import LoomKirigami

// A few albums side by side with their names, as big as the width allows; on narrow pages they wrap into rows.
Grid {
    id: root
    required property YearStyle st
    property var albums: []
    property real maxSide: st.px(st.wide ? 170 : 150)
    property real minSide: st.px(st.wide ? 88 : 96)
    property int size: st.small
    property bool fan: false
    property bool center: false
    readonly property int n: albums.length
    readonly property real gap: st.px(st.wide ? 20 : 14)
    readonly property real side: Math.floor(Math.min(maxSide, (width - (columns - 1) * gap) / columns))
    columns: {
        const most = Math.max(1, Math.floor((width + gap) / (minSide + gap)));
        // No cover alone in the last row: four are two and two, five three and two.
        return n <= most ? Math.max(1, n) : n % most === 1 && most > 2 ? most - 1 : most;
    }
    columnSpacing: gap
    rowSpacing: st.px(18)
    visible: n > 0
    leftPadding: center ? Math.max(0, (width - columns * side - (columns - 1) * gap) / 2) : 0

    Repeater {
        model: root.albums
        delegate: YearCover {
            required property var modelData
            required property int index
            st: root.st
            album: modelData
            side: root.side
            size: root.size
            dimmed: modelData.played === false
            extra: modelData.time || modelData.work || ""
            tilt: root.fan ? (index - (root.n - 1) / 2) * 2.4 : 0
        }
    }
}
