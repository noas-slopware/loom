import QtQuick
import QtQuick.Layouts
import LoomKirigami

// An album: its cover with the texts that belong to it under it (caption: false = the cover alone, its names in a tooltip).
ColumnLayout {
    id: root
    required property YearStyle st
    property var album: ({})
    property real side: 100
    property bool caption: true
    property int size: st.small
    property bool center: false
    property bool dimmed: false
    property bool shadow: true
    property string extra: ""              // a third line in the page's colour (listening time, a work)
    property real tilt: 0
    spacing: st.px(2)
    width: side

    Item {
        implicitWidth: root.side
        implicitHeight: root.side
        rotation: root.tilt
        Layout.bottomMargin: root.caption && (title.visible || artist.visible) ? root.st.px(6) : 0
        CoverImage {
            id: art
            anchors.fill: parent
            imageKey: String((root.album && root.album.image) || "")
            requestSize: root.st.card || root.side > 200 ? 512 : 300
            radius: root.st.radius
            shadow: root.shadow && !root.dimmed
            opacity: root.dimmed ? 0.35 : 1
            maxIcon: root.side * 0.4
            readonly property YearPending pending: YearPending { st: root.st; status: art.status }
        }
        Accessible.role: Accessible.Graphic
        Accessible.name: [root.album.title, root.album.artist].filter(x => !!x).join(", ")
    }
    YearText {
        id: title
        st: root.st
        visible: root.caption && text !== ""
        runs: (root.album && root.album.title) || ""
        size: root.size
        strong: true
        Layout.preferredWidth: root.side
        horizontalAlignment: root.center ? Text.AlignHCenter : Text.AlignLeft
    }
    YearText {
        id: artist
        st: root.st
        visible: root.caption && text !== ""
        runs: (root.album && root.album.artist) || ""
        size: root.size
        color: root.st.dim
        Layout.preferredWidth: root.side
        horizontalAlignment: root.center ? Text.AlignHCenter : Text.AlignLeft
    }
    YearText {
        st: root.st
        visible: root.caption && text !== ""
        runs: root.extra
        size: root.size
        strong: true
        color: root.st.accent
        Layout.preferredWidth: root.side
        horizontalAlignment: root.center ? Text.AlignHCenter : Text.AlignLeft
    }
}
