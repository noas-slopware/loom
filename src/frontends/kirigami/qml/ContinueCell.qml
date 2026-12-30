import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Continue Listening tile, before the first cover of Recent activity's Played row: what the profile played in another zone,
// or on a phone in Roon ARC, and did not finish. A click goes on with it in the selected zone; the X takes it away.
Item {
    id: root
    property bool selectMode: false     // the page is ticking covers: this one can't be ticked
    readonly property var s: (Roon.continueListening || {}).session || ({})
    readonly property var portraits: Ui.listOf(s.portraits).slice(0, 3)
    readonly property string from: s.zoneName ? "from " + s.zoneName : ""
    // Names are the Core's text: nothing in them is markup.
    function plain(t) { return String(t || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    readonly property string line: Ui.listOf(s.line).map(p => p.strong ? "<b>" + plain(p.text) + "</b>" : plain(p.text)).join("")
    // The highlight, pulled toward the text colour: a pale highlight stays readable.
    readonly property color accent: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
    function go() { Roon.muse("continueListeningPlay"); }

    implicitWidth: Kirigami.Units.gridUnit * 10
    implicitHeight: card.height + Kirigami.Units.smallSpacing + texts.implicitHeight
    enabled: !selectMode
    opacity: enabled ? 1 : 0.5
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: ["Continue Listening", s.text, s.countText, from].filter(x => !!x).join(", ")
    Accessible.onPressAction: go()
    Keys.onReturnPressed: go()
    Keys.onEnterPressed: go()
    Keys.onSpacePressed: go()

    HoverHandler { id: hover }
    // Under the content: the X takes its own clicks.
    MouseArea {
        id: press
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.go()
    }

    Rectangle {
        id: card
        width: parent.width
        height: width
        radius: Kirigami.Units.cornerRadius * 2
        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, press.pressed ? 0.34 : hover.hovered ? 0.28 : 0.22)
        border.width: root.activeFocus ? 2 : 1
        border.color: root.activeFocus ? Kirigami.Theme.focusColor : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.5)

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing
            spacing: 0
            Controls.Label {
                text: "CONTINUE"
                font.family: Ui.smallFont.family
                font.pointSize: Ui.smallFont.pointSize
                font.weight: Font.DemiBold
                font.letterSpacing: 1
            }
            // What is left of the card, as a circle: the ring and the faces in it.
            Item {
                id: dial
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: Kirigami.Units.smallSpacing
                readonly property real d: Math.floor(Math.min(width, height))
                readonly property real stroke: 4
                Item {
                    id: ring
                    anchors.centerIn: parent
                    width: dial.d
                    height: dial.d
                    readonly property real r: (width - dial.stroke) / 2
                    Shape {
                        anchors.fill: parent
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            fillColor: "transparent"
                            strokeWidth: dial.stroke
                            capStyle: ShapePath.RoundCap
                            strokeColor: root.s.radio ? root.accent : Qt.alpha(Kirigami.Theme.textColor, 0.15)
                            strokeStyle: root.s.radio ? ShapePath.DashLine : ShapePath.SolidLine
                            dashPattern: [0.5, 2]
                            PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2; radiusX: ring.r; radiusY: ring.r; startAngle: 0; sweepAngle: 360 }
                        }
                        ShapePath {
                            fillColor: "transparent"
                            strokeWidth: dial.stroke
                            capStyle: ShapePath.RoundCap
                            strokeColor: root.s.radio || !(root.s.progress > 0) ? "transparent" : root.accent
                            PathAngleArc { centerX: ring.width / 2; centerY: ring.height / 2; radiusX: ring.r; radiusY: ring.r; startAngle: -90; sweepAngle: 360 * Math.min(1, root.s.progress || 0) }
                        }
                    }
                    // One face fills the ring, two stand side by side, three make a triangle; nobody known: the cover.
                    Repeater {
                        model: root.portraits
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            readonly property int n: root.portraits.length
                            width: Math.round(ring.width * (n === 1 ? 0.82 : n === 2 ? 0.48 : 0.43))
                            height: width
                            radius: width / 2
                            color: card.color
                            x: Math.round(ring.width * (n === 1 ? 0.5 : n === 2 ? 0.3 + index * 0.4 : [0.5, 0.3, 0.7][index]) - width / 2)
                            y: Math.round(ring.height * (n === 3 ? [0.31, 0.65, 0.65][index] : 0.5) - height / 2)
                            z: -index
                            PersonAvatar {
                                anchors.fill: parent
                                anchors.margins: parent.n === 1 ? 0 : 2
                                name: parent.modelData.name || ""
                                imageKey: parent.modelData.image || ""
                                requestSize: 200
                            }
                        }
                    }
                    CoverImage {
                        visible: root.portraits.length === 0
                        anchors.centerIn: parent
                        width: Math.round(parent.width * 0.82)
                        height: width
                        round: true
                        imageKey: visible ? root.s.image || "" : ""
                        requestSize: 200
                        fallbackIcon: root.s.radio ? "radio" : "media-optical-audio"
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.s.countText || ""
                textFormat: Text.PlainText
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            RowLayout {
                Layout.fillWidth: false
                Layout.alignment: Qt.AlignHCenter
                Layout.maximumWidth: parent.width
                visible: root.from !== ""
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    visible: !!root.s.arc
                    source: "smartphone-symbolic"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Layout.preferredWidth
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.from
                    textFormat: Text.PlainText
                    font: Ui.smallFont
                    elide: Text.ElideRight
                }
            }
        }
        Controls.ToolButton {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Kirigami.Units.smallSpacing / 2
            icon.name: "dialog-close"
            text: "Dismiss"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: Roon.muse("continueListeningDismiss")
            // Enter on the X is the X's.
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
        }
    }

    ColumnLayout {
        id: texts
        anchors.top: card.bottom
        anchors.topMargin: Kirigami.Units.smallSpacing
        width: parent.width
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            text: "Continue Listening"
            elide: Text.ElideRight
            font.weight: Font.DemiBold
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.line
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
