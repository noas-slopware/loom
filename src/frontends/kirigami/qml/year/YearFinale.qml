import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The last page: thanks, and the year's cards to share. Six of them, the rest on request.
GridLayout {
    id: root
    required property YearStyle st
    property var pages: []
    property bool all: false
    signal cardChosen(int index)
    readonly property bool touch: Kirigami.Settings.isMobile || Kirigami.Settings.tabletMode || !st.wide

    columns: st.wide ? 2 : 1
    uniformCellWidths: st.wide
    columnSpacing: st.px(64)
    rowSpacing: st.px(26)

    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: root.all ? Qt.AlignTop : Qt.AlignVCenter
        spacing: root.st.px(8)
        YearText { st: root.st; runs: "Thanks for listening."; size: root.st.px(root.st.wide ? 72 : 46); strong: true }
        YearText { st: root.st; runs: "Now share the love."; size: root.st.px(root.st.wide ? 30 : 23); strong: true; color: root.st.accent }
        YearText { st: root.st; Layout.topMargin: root.st.px(6); runs: root.touch ? "Tap any card to share." : "Click any card to share."; color: root.st.dim }
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignVCenter
        spacing: root.st.px(8)
        Repeater {
            model: root.all ? root.pages : root.pages.slice(0, 6)
            delegate: Controls.AbstractButton {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                padding: root.st.px(12)
                leftPadding: root.st.px(16)
                rightPadding: root.st.px(16)
                hoverEnabled: true
                Accessible.name: "Share " + (modelData.eyebrow || "") + ": " + (modelData.fact || "")
                onClicked: root.cardChosen(index)
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                background: Rectangle {
                    radius: root.st.px(8)
                    color: root.st.mix(root.st.base, root.st.accent, row.down ? 0.26 : row.hovered ? 0.18 : root.st.dark ? 0.12 : 0.03)
                    border.width: row.visualFocus ? 2 : 1
                    border.color: row.visualFocus ? root.st.accent : root.st.mix(root.st.base, root.st.accent, 0.3)
                }
                contentItem: RowLayout {
                    spacing: root.st.px(14)
                    YearText { st: root.st; runs: String(row.index + 1); size: root.st.px(18); strong: true; color: root.st.accent; Layout.fillWidth: false; Layout.preferredWidth: root.st.px(26) }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        YearText { st: root.st; runs: row.modelData.eyebrow || ""; size: root.st.small; color: root.st.dim }
                        YearText { st: root.st; runs: row.modelData.fact || ""; strong: true }
                    }
                    YearText { st: root.st; runs: "Share ›"; size: root.st.small; strong: true; color: root.st.accent; Layout.fillWidth: false }
                }
            }
        }
        Controls.Button {
            visible: !root.all && root.pages.length > 6
            Layout.topMargin: root.st.px(6)
            Layout.alignment: Qt.AlignHCenter
            icon.name: "go-down"
            text: "View all " + root.pages.length + " cards"
            onClicked: root.all = true
        }
    }
}
