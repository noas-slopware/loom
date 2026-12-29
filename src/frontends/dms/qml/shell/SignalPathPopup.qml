import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's signal path popup (survey: win_signal_path). Title "Signal path: <label>", a hint,
// then one block per available endpoint (name, its dot, red "Clipping", "Processing speed: Nx")
// with the stages as a vertical chain. A click on a stage opens its "Learn more" text under
// it. On a phone width it is a bottom sheet (modal, full width) instead of a popup over the bar.
LoomPopup {
    id: root
    readonly property var sp: Roon.signalPath || ({})
    readonly property var endpoints: (sp.endpoints || []).filter(e => e.available !== false)
    // Which stage's "Learn more" is open ("<endpoint id>/<uid>"), one at a time.
    property string learn: ""
    // Endpoints folded shut by their header (only zones with several endpoints can fold).
    property var folded: ({})
    property Item anchorItem
    property Item bar                   // what the light stands in: the popup clears all of it

    function openFrom(item, inside) {
        anchorItem = item;
        bar = inside || item;
        learn = "";
        folded = ({});
        open();
    }
    function speedText(v) {
        return "Processing speed: " + (Math.round(v * 10) / 10) + "x";
    }
    function place() {
        if (!parent)
            return;
        if (sheet) {
            x = 0;
            y = parent.height - height;
            return;
        }
        const p = anchorItem ? anchorItem.mapToItem(parent, 0, 0) : Qt.point(parent.width / 2, parent.height);
        x = Math.max(margins, Math.min(p.x - 16, parent.width - width - margins));
        const top = bar ? bar.mapToItem(parent, 0, 0).y : p.y;
        const above = top - height - Style.spacingS, below = top + (bar ? bar.height : 0) + Style.spacingS;
        // Above the light; under it when there is no room above and there is below.
        y = above >= margins || below + height > parent.height - margins ? Math.max(margins, above) : below;
    }
    onAboutToShow: place()
    onHeightChanged: if (visible) place()

    parent: Overlay.overlay
    padding: Style.spacingL
    width: sheet ? parent.width : Math.min(382, parent ? parent.width * 0.7 : 382)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // One word per stage kind: Roon draws a picture per kind, these glyphs stand in for them.
    // Roon's stage bubbles (prop signalPath stages[].bubble) as Material symbols.
    function bubbleGlyph(b) {
        return ({ signal_path_meridian: "speaker", signal_path_airplay: "airplay", signal_path_devialet: "speaker",
                  signal_path_sonos: "speaker_group", signal_path_kef: "speaker", signal_path_songcast_direct: "cast",
                  signal_path_roonspeakers: "settings_input_antenna", signal_path_mqa: "high_quality",
                  signal_path_default_output: "volume_up" })[b] || "";
    }
    function glyph(kind) {
        switch (kind) {
        case "Source": return "music_note";
        case "Raat": return "lan";
        case "Output": return "speaker";
        case "ParametricEQ": case "ProceduralEQ": case "OpenHeadphones": case "Convolution": case "Crossfeed": return "tune";
        case "SampleRateConversion": case "DsdSampleRateConversion": case "DsdToPcm": case "PcmToDsd": return "swap_vert";
        case "VolumeNormalization": case "DigitalVolume": case "AnalogVolume": case "HeadroomGain": return "volume_up";
        default: return "graphic_eq";
        }
    }

    contentItem: Column {
        spacing: Style.spacingS
        Row {
            width: parent.width
            spacing: Style.spacingXS
            LineText {
                id: titleStatic
                text: "Signal path" + (root.sp.label ? ": " : "")
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                anchors.verticalCenter: parent.verticalCenter
            }
            LineText {
                id: titleLabel
                visible: !!root.sp.label
                text: root.sp.label || ""
                width: Math.min(implicitWidth, parent.width - titleStatic.width - Style.spacingXS)
                // one title line: the label in the quality's colour, the same size and baseline as "Signal path:"
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                color: Style.primary
                anchors.baseline: titleStatic.baseline
            }
        }
        LineText {
            width: parent.width
            text: "Click on any stage of the path to Learn more"
            font.pixelSize: Style.fontSizeSmall
            color: Style.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            bottomPadding: Style.spacingXS
        }
        DFlickable {
            id: flick
            width: parent.width
            height: Math.min(body.implicitHeight, (root.parent ? root.parent.height * (root.sheet ? 0.85 : 0.7) : 600) - 110)
            contentHeight: body.implicitHeight
            clip: true
            interactive: contentHeight > height
            Column {
                id: body
                width: flick.width
                spacing: Style.spacingM
                Repeater {
                    model: root.endpoints
                    delegate: Column {
                        id: ep
                        required property var modelData
                        required property int index
                        readonly property bool multi: root.endpoints.length > 1
                        readonly property bool open: !multi || !root.folded[modelData.id]
                        width: body.width
                        spacing: 2
                        // Endpoint header: name (a link-ish toggle when there are several), its dot, Clipping, speed.
                        Item {
                            id: head
                            width: parent.width
                            height: Math.max(40, headCol.implicitHeight + Style.spacingS)
                            Row {
                                anchors.left: parent.left
                                anchors.leftMargin: ep.multi ? Style.spacingS : 0
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Style.spacingS
                                DIcon {
                                    color: Style.onSurfaceVariant
                                    visible: ep.multi
                                    name: ep.open ? "remove" : "add"
                                    size: Style.iconSizeMedium
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Column {
                                    id: headCol
                                    width: parent.width - (ep.multi ? Style.iconSizeMedium + Style.spacingS : 0) - epDot.width - Style.spacingS
                                    anchors.verticalCenter: parent.verticalCenter
                                    Row {
                                        width: parent.width
                                        spacing: Style.spacingS
                                        LineText {
                                            id: epName
                                            width: Math.min(implicitWidth, parent.width - (epClip.visible ? epClip.width + Style.spacingS : 0))
                                            text: ep.modelData.name || "Unnamed"
                                            font.pixelSize: ep.multi ? Style.fontSizeLarge : Style.fontSizeMedium
                                            font.weight: Style.fontWeightMedium
                                            color: ep.multi ? Style.primary : Style.onSurface
                                        }
                                        LineText {
                                            id: epClip
                                            visible: !!ep.modelData.clipping
                                            text: "Clipping"
                                            font.pixelSize: Style.fontSizeSmall
                                            font.weight: Style.fontWeightMedium
                                            color: Style.error
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                    }
                                    LineText {
                                        visible: ep.modelData.processingSpeed !== null && ep.modelData.processingSpeed !== undefined && ep.modelData.processingSpeed < 100
                                        width: parent.width
                                        text: root.speedText(ep.modelData.processingSpeed || 0)
                                        font.pixelSize: Style.fontSizeSmall
                                        color: Style.onSurfaceVariant
                                    }
                                }
                                SignalDot {
                                    id: epDot
                                    tone: ep.modelData.tone || "off"
                                    showOff: false
                                    size: 20
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            StateLayer {
                                id: headMouse
                                cornerRadius: Style.cornerRadiusS
                                disabled: !ep.multi
                                anchors.fill: parent
                                enabled: ep.multi
                                onClicked: {
                                    const f = Object.assign({}, root.folded);
                                    f[ep.modelData.id] = !f[ep.modelData.id];
                                    root.folded = f;
                                }
                            }
                        }
                        // Stages.
                        Repeater {
                            model: ep.open ? ep.modelData.stages || [] : []
                            delegate: Item {
                                id: st
                                required property var modelData
                                required property int index
                                readonly property int count: (ep.modelData.stages || []).length
                                readonly property string key: ep.modelData.id + "/" + modelData.uid
                                readonly property bool shown: root.learn === key
                                width: ep.width
                                height: stageRow.height + (shown ? learnBox.height + Style.spacingS : 0)
                                // The chain: a line through every node, joined between rows.
                                Rectangle {
                                    visible: st.count > 1
                                    x: 19
                                    width: 2
                                    y: st.index === 0 ? 20 : 0
                                    height: st.index === 0 ? parent.height - 20 : st.index === st.count - 1 ? 20 : parent.height
                                    color: Style.outlineVariant
                                }
                                Item {
                                    id: stageRow
                                    width: parent.width
                                    height: Math.max(48, stageText.implicitHeight + Style.spacingS * 2)
                                    // Roon's leading bubble: the stage's streaming kind (`bubble`), the source's
                                    // format in caps, otherwise the circle with the stage's glyph.
                                    Rectangle {
                                        readonly property string bubble: st.modelData.bubble || ""
                                        readonly property bool formatBubble: st.index === 0 && bubble === ""
                                        readonly property string formatText: ((st.modelData.subtitle || st.modelData.title || "").split(" ")[0] || "").toUpperCase()
                                        x: formatBubble ? Math.max(0, 20 - width / 2) : 6
                                        y: 6
                                        width: formatBubble ? Math.max(28, fmt.implicitWidth + Style.spacingS * 2) : 28
                                        height: 28; radius: 14
                                        anchors.verticalCenter: undefined
                                        color: bubble !== "" ? Style.primaryContainer : st.index === 0 ? Style.secondaryContainer : Style.chipSurfaceNested
                                        border.width: 2
                                        border.color: Style.chipSurfaceNested
                                        LineText {
                                            id: fmt
                                            visible: parent.formatBubble
                                            anchors.centerIn: parent
                                            text: parent.formatText
                                            font.pixelSize: 10
                                            font.weight: Style.fontWeightMedium
                                            color: Style.onSecondaryContainer
                                        }
                                        DIcon {
                                            visible: !parent.formatBubble
                                            anchors.centerIn: parent
                                            name: root.bubbleGlyph(parent.bubble) || root.glyph(st.modelData.kind)
                                            size: 16
                                            color: parent.bubble !== "" ? Style.onPrimaryContainer : st.index === 0 ? Style.onSecondaryContainer : Style.onSurfaceVariant
                                        }
                                    }
                                    Column {
                                        id: stageText
                                        anchors.left: parent.left
                                        anchors.leftMargin: 52
                                        anchors.right: stageDot.left
                                        anchors.rightMargin: Style.spacingS
                                        anchors.verticalCenter: parent.verticalCenter
                                        LineText { width: parent.width; text: st.modelData.title || ""; font.weight: Style.fontWeightMedium }
                                        LineText {
                                            width: parent.width
                                            visible: text !== ""
                                            text: st.modelData.subtitle || ""
                                            font.pixelSize: Style.fontSizeSmall
                                            color: Style.onSurfaceVariant
                                        }
                                    }
                                    SignalDot {
                                        id: stageDot
                                        anchors.right: parent.right
                                        anchors.rightMargin: Style.spacingS
                                        anchors.verticalCenter: parent.verticalCenter
                                        size: 20
                                        tone: st.modelData.tone || "off"
                                        showOff: false
                                    }
                                    StateLayer {
                                        id: stageMouse
                                        anchors.fill: parent
                                        anchors.leftMargin: 44
                                        cornerRadius: Style.cornerRadiusS
                                        focused: st.shown
                                        onClicked: root.learn = st.shown ? "" : st.key
                                    }
                                    Loader {
                                        active: stageDotArea.containsMouse && !!st.modelData.label
                                        sourceComponent: Item { LoomTooltip { target: stageDot; text: st.modelData.label } }
                                    }
                                    MouseArea { id: stageDotArea; anchors.fill: stageDot; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                                }
                                Rectangle {
                                    id: learnBox
                                    visible: st.shown
                                    x: 52
                                    y: stageRow.height
                                    width: parent.width - 52 - Style.spacingS
                                    height: learnText.implicitHeight + Style.spacingM * 2
                                    radius: Style.cornerRadiusM
                                    color: Style.chipSurfaceNested
                                    LineText {
                                        id: learnText
                                        anchors.fill: parent
                                        anchors.margins: Style.spacingM
                                        text: st.modelData.learnMore || ""
                                        wrapMode: Text.WordWrap
                                        elide: Text.ElideNone
                                        font.pixelSize: Style.fontSizeSmall
                                        verticalAlignment: Text.AlignTop
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
