import QtQuick
import QtQuick.Shapes
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's Continue Listening tile, the first of Recent activity's Played row: what the profile played in another zone, or on
// a phone in Roon ARC, and did not finish. A click goes on with it in the selected zone; the X takes it away.
Item {
    id: root
    readonly property var s: (Roon.continueListening || {}).session || ({})
    readonly property var portraits: Ui.listOf(s.portraits).slice(0, 3)
    readonly property string from: s.zoneName ? "from " + s.zoneName : ""
    // Names are the Core's text: nothing in them is markup.
    function plain(t) { return String(t || "").replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    readonly property string line: Ui.listOf(s.line).map(p => p.strong ? "<b>" + plain(p.text) + "</b>" : plain(p.text)).join("")
    function go() { Roon.muse("continueListeningPlay"); }

    TileSurface {
        id: surface
        lit: hover.hovered
        Accessible.name: ["Continue Listening", root.s.text, root.s.countText, root.from].filter(x => x).join(", ")
        onActivated: root.go()
    }
    Rectangle {
        id: card
        width: parent.width
        height: width
        scale: 1 - surface.drawIn * 2 / width
        radius: Style.cornerRadiusL
        color: Style.secondaryContainer
        clip: true
        DIcon {
            anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: -Style.spacingM
            name: root.s.radio ? "sensors" : "play_arrow"; filled: true; size: 112
            color: Style.withAlpha(Style.onSecondaryContainer, 0.07)
        }
        LineText {
            x: Style.spacingM; y: Style.spacingM
            text: "CONTINUE"
            font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; font.letterSpacing: 1
            color: Style.onSecondaryContainer
        }
        Item {
            id: dial
            anchors.horizontalCenter: parent.horizontalCenter
            y: 34
            width: 96; height: 96
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    fillColor: "transparent"; strokeWidth: 4; capStyle: ShapePath.RoundCap
                    strokeColor: root.s.radio ? Style.primary : Style.withAlpha(Style.onSecondaryContainer, 0.18)
                    strokeStyle: root.s.radio ? ShapePath.DashLine : ShapePath.SolidLine
                    dashPattern: [0.5, 2]
                    PathAngleArc { centerX: 48; centerY: 48; radiusX: 46; radiusY: 46; startAngle: 0; sweepAngle: 360 }
                }
                ShapePath {
                    fillColor: "transparent"; strokeWidth: 4; capStyle: ShapePath.RoundCap
                    strokeColor: root.s.radio || !(root.s.progress > 0) ? "transparent" : Style.primary
                    PathAngleArc { centerX: 48; centerY: 48; radiusX: 46; radiusY: 46; startAngle: -90; sweepAngle: 360 * Math.min(1, root.s.progress || 0) }
                }
            }
            // One face fills the ring, two stand side by side, three make a triangle; nobody known: the cover.
            Repeater {
                model: root.portraits.length ? root.portraits : [{ name: "", image: root.s.image || "", cover: true }]
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    readonly property int n: Math.max(1, root.portraits.length)
                    width: n === 1 ? 80 : n === 2 ? 48 : 42
                    height: width; radius: width / 2
                    color: Style.secondaryContainer
                    x: n === 1 ? 8 : n === 2 ? 4 + index * 40 : index === 0 ? 27 : index === 1 ? 7 : 47
                    y: n === 1 ? 8 : n === 2 ? 24 : index === 0 ? 9 : 43
                    z: -index
                    CoverArt {
                        anchors.fill: parent
                        anchors.margins: parent.n === 1 ? 0 : 2
                        circle: true
                        imageKey: parent.modelData.image || ""
                        placeholderIcon: parent.modelData.cover ? "music_note" : "person"
                        placeholderText: parent.modelData.cover ? "" : Ui.initials(parent.modelData.name || "")
                        requestSize: 200
                    }
                }
            }
        }
        Column {
            anchors.bottom: parent.bottom; anchors.bottomMargin: Style.spacingS + 2
            x: Style.spacingS
            width: parent.width - x * 2
            LineText {
                width: parent.width; horizontalAlignment: Text.AlignHCenter
                text: root.s.countText || ""
                font.weight: Style.fontWeightMedium
                color: Style.onSecondaryContainer
            }
            Row {
                visible: root.from !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Style.spacingXS
                DIcon { visible: !!root.s.arc; name: "smartphone"; size: Style.fontSizeMedium; color: Style.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                LineText {
                    width: Math.min(implicitWidth, card.width - Style.spacingS * 2 - (root.s.arc ? Style.fontSizeMedium + Style.spacingXS : 0))
                    text: root.from
                    font.pixelSize: Style.fontSizeSmall
                    color: Style.onSecondaryContainer
                }
            }
        }
        LoomIconButton {
            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingXS
            buttonSize: Style.buttonHeightXS
            iconSize: Style.iconSizeMedium
            iconName: "close"
            iconColor: Style.onSecondaryContainer
            tooltipText: "Dismiss"
            onClicked: Roon.muse("continueListeningDismiss")
        }
    }
    Column {
        anchors.top: card.bottom
        anchors.topMargin: Style.spacingS
        width: parent.width
        LineText { width: parent.width; text: "Continue Listening"; font.weight: Style.fontWeightMedium }
        LineText {
            width: parent.width
            text: root.line
            textFormat: Text.StyledText
            wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
            color: Style.onSurfaceVariant
        }
    }
    HoverHandler { id: hover; margin: Style.spacingS }
}
