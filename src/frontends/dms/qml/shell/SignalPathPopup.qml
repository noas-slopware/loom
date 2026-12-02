import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's signal path popup (survey: win_signal_path). Title "Signal path: <label>", a hint,
// then one block per available endpoint (name, its dot, red "Clipping", "Processing speed: Nx")
// with the stages as a vertical chain. A click on a stage opens its "Learn more" text under
// it. On a phone width it is a bottom sheet (modal, full width) instead of a popup over the bar.
Popup {
    id: root
    focus: true
    readonly property var sp: Roon.signalPath || ({})
    readonly property var endpoints: (sp.endpoints || []).filter(e => e.available !== false)
    readonly property bool sheet: parent ? parent.width < 600 : false
    // Which stage's "Learn more" is open ("<endpoint id>/<uid>"), one at a time.
    property string learn: ""
    // Endpoints folded shut by their header (only zones with several endpoints can fold).
    property var folded: ({})
    property Item anchorItem

    function openFrom(item) {
        anchorItem = item;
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
        y = Math.max(margins, p.y - height - Ui.spacingS);
    }
    onAboutToShow: place()
    onHeightChanged: if (visible) place()

    parent: Overlay.overlay
    modal: sheet
    dim: sheet
    margins: sheet ? 0 : Ui.spacingS
    padding: Ui.spacingL
    width: sheet ? parent.width : Math.min(382, parent ? parent.width * 0.7 : 382)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    background: PopupSurface {
        radius: root.sheet ? Theme.radius("xl") : Theme.radius("l")
        // The sheet sits on the window's bottom edge: its lower corners run off-screen.
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.mediumDuration }
        NumberAnimation { property: "scale"; from: root.sheet ? 1 : 0.92; to: 1; duration: Ui.longDuration; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }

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
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingS
        Row {
            width: parent.width
            spacing: Ui.spacingXS
            StyledText {
                id: titleStatic
                text: "Signal path" + (root.sp.label ? ": " : "")
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
                anchors.verticalCenter: parent.verticalCenter
            }
            StyledText {
                id: titleLabel
                visible: !!root.sp.label
                text: root.sp.label || ""
                width: Math.min(implicitWidth, parent.width - titleStatic.width - Ui.spacingXS)
                // one title line: the label in the quality's colour, the same size and baseline as "Signal path:"
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
                color: Theme.primary
                anchors.baseline: titleStatic.baseline
            }
        }
        StyledText {
            width: parent.width
            text: "Click on any stage of the path to Learn more"
            font.pixelSize: Ui.fontSizeSmall
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            bottomPadding: Ui.spacingXS
        }
        Flickable {
            id: flick
            width: parent.width
            height: Math.min(body.implicitHeight, (root.parent ? root.parent.height * (root.sheet ? 0.85 : 0.7) : 600) - 110)
            contentHeight: body.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollBar.vertical: ScrollBar { policy: flick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            SmoothWheel {}
            Column {
                id: body
                width: flick.width
                spacing: Ui.spacingM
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
                            height: Math.max(40, headCol.implicitHeight + Ui.spacingS)
                            StateLayer { visible: ep.multi; radius: Theme.radius("s"); hovered: headMouse.containsMouse; pressed: headMouse.pressed }
                            Row {
                                anchors.left: parent.left
                                anchors.leftMargin: ep.multi ? Ui.spacingS : 0
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Ui.spacingS
                                DIcon {
                                    visible: ep.multi
                                    name: ep.open ? "remove" : "add"
                                    size: Ui.iconSizeMedium
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Column {
                                    id: headCol
                                    width: parent.width - (ep.multi ? Ui.iconSizeMedium + Ui.spacingS : 0) - epDot.width - Ui.spacingS
                                    anchors.verticalCenter: parent.verticalCenter
                                    Row {
                                        width: parent.width
                                        spacing: Ui.spacingS
                                        StyledText {
                                            id: epName
                                            width: Math.min(implicitWidth, parent.width - (epClip.visible ? epClip.width + Ui.spacingS : 0))
                                            text: ep.modelData.name || "Unnamed"
                                            font.pixelSize: ep.multi ? Ui.fontSizeLarge : Ui.fontSizeMedium
                                            font.weight: Ui.fontWeightMedium
                                            color: ep.multi ? Theme.primary : Theme.onSurface
                                        }
                                        StyledText {
                                            id: epClip
                                            visible: !!ep.modelData.clipping
                                            text: "Clipping"
                                            font.pixelSize: Ui.fontSizeSmall
                                            font.weight: Ui.fontWeightMedium
                                            color: Theme.error
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                    }
                                    StyledText {
                                        visible: ep.modelData.processingSpeed !== null && ep.modelData.processingSpeed !== undefined && ep.modelData.processingSpeed < 100
                                        width: parent.width
                                        text: root.speedText(ep.modelData.processingSpeed || 0)
                                        font.pixelSize: Ui.fontSizeSmall
                                        color: Theme.onSurfaceVariant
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
                            MouseArea {
                                id: headMouse
                                anchors.fill: parent
                                enabled: ep.multi
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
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
                                height: stageRow.height + (shown ? learnBox.height + Ui.spacingS : 0)
                                // The chain: a line through every node, joined between rows.
                                Rectangle {
                                    visible: st.count > 1
                                    x: 19
                                    width: 2
                                    y: st.index === 0 ? 20 : 0
                                    height: st.index === 0 ? parent.height - 20 : st.index === st.count - 1 ? 20 : parent.height
                                    color: Theme.outlineVariant
                                }
                                Item {
                                    id: stageRow
                                    width: parent.width
                                    height: Math.max(48, stageText.implicitHeight + Ui.spacingS * 2)
                                    StateLayer { anchors.leftMargin: 44; radius: Theme.radius("s"); hovered: stageMouse.containsMouse; pressed: stageMouse.pressed; selected: st.shown }
                                    // Roon's leading bubble: the stage's streaming kind (`bubble`), the source's
                                    // format in caps, otherwise the circle with the stage's glyph.
                                    Rectangle {
                                        readonly property string bubble: st.modelData.bubble || ""
                                        readonly property bool formatBubble: st.index === 0 && bubble === ""
                                        readonly property string formatText: ((st.modelData.subtitle || st.modelData.title || "").split(" ")[0] || "").toUpperCase()
                                        x: formatBubble ? Math.max(0, 20 - width / 2) : 6
                                        y: 6
                                        width: formatBubble ? Math.max(28, fmt.implicitWidth + Ui.spacingS * 2) : 28
                                        height: 28; radius: 14
                                        anchors.verticalCenter: undefined
                                        color: bubble !== "" ? Theme.primaryContainer : st.index === 0 ? Theme.secondaryContainer : Theme.surfaceContainerHigh
                                        border.width: 2
                                        border.color: Theme.surfaceContainerHighest
                                        StyledText {
                                            id: fmt
                                            visible: parent.formatBubble
                                            anchors.centerIn: parent
                                            text: parent.formatText
                                            font.pixelSize: 10
                                            font.weight: Ui.fontWeightMedium
                                            color: Theme.onSecondaryContainer
                                        }
                                        DIcon {
                                            visible: !parent.formatBubble
                                            anchors.centerIn: parent
                                            name: root.bubbleGlyph(parent.bubble) || root.glyph(st.modelData.kind)
                                            size: 16
                                            color: parent.bubble !== "" ? Theme.onPrimaryContainer : st.index === 0 ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                                        }
                                    }
                                    Column {
                                        id: stageText
                                        anchors.left: parent.left
                                        anchors.leftMargin: 52
                                        anchors.right: stageDot.left
                                        anchors.rightMargin: Ui.spacingS
                                        anchors.verticalCenter: parent.verticalCenter
                                        StyledText { width: parent.width; text: st.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                                        StyledText {
                                            width: parent.width
                                            visible: text !== ""
                                            text: st.modelData.subtitle || ""
                                            font.pixelSize: Ui.fontSizeSmall
                                            color: Theme.onSurfaceVariant
                                        }
                                    }
                                    SignalDot {
                                        id: stageDot
                                        anchors.right: parent.right
                                        anchors.rightMargin: Ui.spacingS
                                        anchors.verticalCenter: parent.verticalCenter
                                        size: 20
                                        tone: st.modelData.tone || "off"
                                        showOff: false
                                    }
                                    MouseArea {
                                        id: stageMouse
                                        anchors.fill: parent
                                        anchors.leftMargin: 44
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.learn = st.shown ? "" : st.key
                                    }
                                    Loader {
                                        active: stageDotArea.containsMouse && !!st.modelData.label
                                        sourceComponent: Item { DTooltip { target: stageDot; text: st.modelData.label } }
                                    }
                                    MouseArea { id: stageDotArea; anchors.fill: stageDot; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                                }
                                Rectangle {
                                    id: learnBox
                                    visible: st.shown
                                    x: 52
                                    y: stageRow.height
                                    width: parent.width - 52 - Ui.spacingS
                                    height: learnText.implicitHeight + Ui.spacingM * 2
                                    radius: Theme.radius("m")
                                    color: Theme.surfaceContainerHigh
                                    StyledText {
                                        id: learnText
                                        anchors.fill: parent
                                        anchors.margins: Ui.spacingM
                                        text: st.modelData.learnMore || ""
                                        wrapMode: Text.WordWrap
                                        elide: Text.ElideNone
                                        font.pixelSize: Ui.fontSizeSmall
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
