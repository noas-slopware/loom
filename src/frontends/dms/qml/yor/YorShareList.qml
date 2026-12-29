import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The story's last page: "Now share the love.", and every page as a row that opens its share card.
YorSplit {
    id: root
    property var pages: []
    property bool all: false
    signal share(int index)
    ratio: 0.42
    YorText { k: root.k; width: parent.width; px: root.k.pick(26, 18); quiet: true; value: "Thanks for listening." }
    YorText { k: root.k; width: parent.width; px: root.k.pick(92, 52); display: true; value: "Now share the love." }
    YorText { k: root.k; width: parent.width; px: root.k.pick(20, 15); quiet: true; value: Ui.compact ? "Tap any card to share." : "Click any card to share." }
    artSpacing: root.k.s(8)
    art: [
        Repeater {
            model: root.all ? root.pages : root.pages.slice(0, 6)
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                property string text: "Share " + modelData.eyebrow   // --press finds it by this
                signal clicked
                onClicked: root.share(index)
                width: root.artW
                height: words.height + root.k.s(root.k.pick(28, 22))
                radius: Style.cornerRadiusL
                color: Style.surface
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: text + ": " + (modelData.fact || "")
                Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { row.clicked(); ev.accepted = true; } }
                YorText { id: num; k: root.k; x: root.k.s(18); width: root.k.s(root.k.pick(52, 40)); anchors.verticalCenter: parent.verticalCenter; px: root.k.pick(32, 24); display: true; tint: Style.primary; value: String(row.index + 1) }
                Column {
                    id: words
                    anchors.left: num.right
                    anchors.right: go.left
                    anchors.rightMargin: root.k.s(12)
                    anchors.verticalCenter: parent.verticalCenter
                    YorText { k: root.k; width: parent.width; px: root.k.pick(14, 12); tint: Style.onSurfaceVariant; value: row.modelData.eyebrow || "" }
                    YorText { k: root.k; width: parent.width; px: root.k.pick(20, 16); strong: true; tint: Style.onSurface; value: row.modelData.fact || "" }
                }
                YorText { id: go; k: root.k; anchors.right: parent.right; anchors.rightMargin: root.k.s(20); anchors.verticalCenter: parent.verticalCenter; px: root.k.pick(16, 14); strong: true; tint: Style.primary; value: "Share ›"; wrapMode: Text.NoWrap }
                Rectangle { visible: row.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: row.radius + 3; color: "transparent"; border.width: 2; border.color: Style.primary }
                StateLayer { id: mouse; stateColor: Style.onSurface; focused: row.activeFocus; anchors.fill: parent; onClicked: row.clicked() }
            }
        },
        LoomButton { visible: !root.all && root.pages.length > 6; variant: "text"; text: "View all " + root.pages.length + " cards"; onClicked: root.all = true }
    ]
}
