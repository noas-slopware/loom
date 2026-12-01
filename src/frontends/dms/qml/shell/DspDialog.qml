import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's MUSE (DSP), laid out for DMS. Roon's structure: the zone (or endpoint) picker, the
// preset line (Save / Revert when modified, Save preset as, Manage presets, Apply changes, the
// overflow with "Automatically apply settings" and "Reset to default"), the Filters list
// (before / items / after) with a switch and a row menu on each, "Bypass all filters", "Add
// filter", and the selected filter's editor on the right. Every control is a loomd call
// (docs/ipc-protocol.md, "MUSE (zone DSP)") and shows what the Core says, never a local guess.
Popup {
    id: root
    focus: true
    signal openSignalPath(Item anchor)

    readonly property var dsp: Roon.zoneDsp || ({})
    readonly property var cfg: dsp.config || null
    readonly property var items: dsp.items || []
    readonly property var endpoints: dsp.endpoints || []
    readonly property bool ready: !!dsp.supported && !dsp.loading && !!cfg
    readonly property bool narrow: width < 760
    property string selOid: ""
    property bool peqOpenAll: false   // screenshot hook: every procedural EQ operation folded open
    function scrollEditor(y) { editFlick.contentY = Math.max(0, Math.min(y, editFlick.contentHeight - editFlick.height)); }
    property bool showEditor: false
    readonly property var sel: {
        for (const i of items)
            if (i.oid === selOid)
                return i;
        return narrow ? null : (items.length ? items[0] : null);
    }
    readonly property var sp: Roon.signalPath || ({})
    function kindIcon(k) {
        switch (k) {
        case "headroom": return "vertical_align_bottom";
        case "src": case "sample_rate_conversion": return "swap_vert";
        case "crossfeed": case "bs2b": return "headphones";
        case "parametricEq": case "parametric_equalizer": return "equalizer";
        case "peq": return "tune";
        case "speakerSetup": case "speaker_setup": return "speaker";
        case "convolution": return "graphic_eq";
        case "headphoneEq": case "headphones_eq": return "headphones";
        case "radiance": return "sensors";
        case "audezePresets": case "audeze_presets": case "audezeSpatializer": case "audeze_spatializer": return "headset";
        case "sonarworks": return "mic";
        default: return "tune";
        }
    }
    function pick(oid) { selOid = oid; showEditor = true; }
    function endpointName() {
        for (const e of endpoints)
            if (e.oid === dsp.endpoint)
                return e.name;
        return endpoints.length ? endpoints[0].name : "";
    }

    modal: true
    dim: true
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(1120, parent ? parent.width - 32 : 1120)
    height: Math.min(820, parent ? parent.height - 32 : 820)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
    onAboutToShow: { Roon.loadZoneDsp(); showEditor = false; }

    contentItem: Item {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        // --- header: MUSE, the endpoint picker, close ---------------------------------------
        Item {
            id: header
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 72
            Column {
                anchors.left: parent.left
                anchors.leftMargin: Ui.spacingXL
                anchors.right: headerRight.left
                anchors.rightMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: "MUSE"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText { width: parent.width; text: "Precision audio control"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
            Row {
                id: headerRight
                anchors.right: parent.right
                anchors.rightMargin: Ui.spacingL
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                DButton {
                    id: endpointBtn
                    visible: root.endpoints.length > 1
                    variant: "tonal"
                    iconName: "speaker_group"
                    text: root.endpointName()
                    buttonHeight: Ui.buttonHeightXS
                    maximumWidth: 260
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: endpointMenu.open()
                    DMenu {
                        id: endpointMenu
                        y: parent.height + 2
                        x: parent.width - width
                        items: root.endpoints.map(e => ({ text: e.name, action: e.oid, checked: e.oid === root.dsp.endpoint }))
                        onTriggered: a => Roon.muse("dspSelectEndpoint", { oid: a })
                    }
                }
                DIconButton { icon: "close"; tooltip: "Close"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.close() }
            }
        }

        // --- the preset line ----------------------------------------------------------------
        Flow {
            id: presetLine
            visible: root.ready
            anchors.top: header.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Ui.spacingXL
            anchors.rightMargin: Ui.spacingXL
            spacing: Ui.spacingS
            height: visible ? implicitHeight : 0
            DButton {
                id: presetBtn
                variant: "tonal"
                iconName: "bookmarks"
                text: root.cfg && root.cfg.activePreset ? root.cfg.activePreset.name : "No preset set"
                buttonHeight: Ui.buttonHeightXS
                maximumWidth: 360
                onClicked: presetMenu.open()
                DMenu {
                    id: presetMenu
                    y: parent.height + 2
                    items: {
                        const l = ((root.cfg && root.cfg.presets) || []).map(p => ({ text: p.name, action: "load:" + p.oid, checked: !!(root.cfg.activePreset && root.cfg.activePreset.oid === p.oid) }));
                        return l.length ? l : [{ text: "You don't have any presets", enabled: false, action: "" }];
                    }
                    onTriggered: a => { if (a.startsWith("load:")) { loadConfirm.target = a.substring(5); loadConfirm.open(); } }
                }
            }
            Rectangle {
                visible: !!(root.cfg && root.cfg.activePresetIsModified)
                height: Ui.buttonHeightXS
                width: modLabel.implicitWidth + Ui.spacingM * 2
                radius: height / 2
                color: Theme.tertiaryContainer
                StyledText { id: modLabel; anchors.centerIn: parent; text: "Modified"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onTertiaryContainer }
            }
            DButton { visible: !!(root.cfg && root.cfg.activePresetIsModified); variant: "text"; text: "Save"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspSaveActive") }
            DButton { visible: !!(root.cfg && root.cfg.activePresetIsModified); variant: "text"; text: "Revert"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspRevert") }
            DButton { variant: "text"; text: "Save preset as"; buttonHeight: Ui.buttonHeightXS; onClicked: savePreset.ask("") }
            DButton { variant: "text"; text: "Manage presets"; buttonHeight: Ui.buttonHeightXS; onClicked: managePresets.open() }
            DButton { visible: !!(root.cfg && root.cfg.isApplyPending); variant: "filled"; text: "Apply changes"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspApply") }
            DIconButton {
                id: overflow
                icon: "more_vert"
                tooltip: "More"
                onClicked: overflowMenu.open()
                DMenu {
                    id: overflowMenu
                    y: parent.height + 2
                    items: [
                        { text: "Automatically apply settings", toggle: true, checked: !!(root.cfg && root.cfg.autoApply), action: "auto" },
                        { text: "Reset to default", icon: "restart_alt", action: "reset" }
                    ]
                    onTriggered: a => {
                        if (a === "auto") Roon.muse("dspSetAutoApply", { on: !(root.cfg && root.cfg.autoApply) });
                        else if (a === "reset") resetConfirm.open();
                    }
                }
            }
        }

        // --- nothing to show ----------------------------------------------------------------
        StyledText {
            visible: !root.ready
            anchors.top: header.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Ui.spacingXL
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
            text: !Roon.currentZone || !Roon.currentZone.name ? "No zone selected. Select a zone to make changes to MUSE."
                : root.dsp.loading ? "Loading MUSE settings…" : "This zone has no MUSE settings."
        }

        // --- the signal path card, at the bottom ---------------------------------------------
        Rectangle {
            id: pathCard
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Ui.spacingL
            height: 64
            radius: Theme.radius("l")
            color: Theme.surfaceContainerLow
            readonly property var ep: {
                const l = (root.sp.endpoints || []).filter(e => e.available !== false);
                return l.length ? l[0] : null;
            }
            StateLayer { visible: !!root.sp.clickable; hovered: pathMouse.containsMouse; pressed: pathMouse.pressed }
            SignalDot {
                id: pathDot
                anchors.left: parent.left
                anchors.leftMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                tone: root.sp.tone || "off"
            }
            Column {
                anchors.left: pathDot.right
                anchors.leftMargin: Ui.spacingM
                anchors.right: pathGo.left
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: "Signal path" + (root.sp.label ? ": " + root.sp.label : ""); font.weight: Ui.fontWeightMedium }
                StyledText {
                    width: parent.width
                    visible: !!pathCard.ep
                    text: pathCard.ep ? (pathCard.ep.stages || []).map(s => s.title).join("  ›  ") : ""
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeSmall
                }
            }
            DIcon { id: pathGo; visible: !!root.sp.clickable; anchors.right: parent.right; anchors.rightMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; name: "chevron_right" }
            MouseArea {
                id: pathMouse
                anchors.fill: parent
                enabled: !!root.sp.clickable
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openSignalPath(pathCard)
            }
        }

        // --- the body: filters on the left, the editor on the right ---------------------------
        Item {
            id: body
            visible: root.ready
            anchors.top: presetLine.bottom
            anchors.topMargin: Ui.spacingM
            anchors.bottom: pathCard.top
            anchors.bottomMargin: Ui.spacingM
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Ui.spacingL
            anchors.rightMargin: Ui.spacingL

            // Filters
            Item {
                id: listPane
                visible: !root.narrow || !root.showEditor
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                width: root.narrow ? parent.width : 320
                Item {
                    id: listHead
                    width: parent.width
                    height: 48
                    StyledText { anchors.left: parent.left; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; text: "Filters"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                    Row {
                        visible: !!root.cfg && (root.cfg.canBypass || root.cfg.canRestore || root.cfg.isBypass)
                        spacing: Ui.spacingS
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { text: "Bypass all filters"; font.pixelSize: Ui.fontSizeSmall; anchors.verticalCenter: parent.verticalCenter }
                        DToggle {
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: !!root.cfg && (root.cfg.isBypass ? root.cfg.canRestore : root.cfg.canBypass)
                            checked: !!root.cfg && !!root.cfg.isBypass
                            onToggled: on => Roon.muse(on ? "dspBypass" : "dspRestore")
                        }
                    }
                }
                Flickable {
                    id: listFlick
                    anchors.top: listHead.bottom
                    anchors.bottom: addBtn.top
                    anchors.bottomMargin: Ui.spacingS
                    width: parent.width
                    clip: true
                    contentHeight: listCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    SmoothWheel {}
                    Column {
                        id: listCol
                        width: listFlick.width - 8
                        spacing: 2
                        Repeater {
                            model: root.items
                            delegate: Item {
                                id: fr
                                required property var modelData
                                required property int index
                                readonly property var prev: index > 0 ? root.items[index - 1] : null
                                readonly property bool newGroup: !!prev && prev.group !== modelData.group
                                readonly property bool movable: modelData.group === "items" && (modelData.canMoveUp || modelData.canMoveDown)
                                width: listCol.width
                                height: 56 + (newGroup ? 8 : 0)
                                ListRow {
                                    id: lr
                                    y: fr.newGroup ? 8 : 0
                                    width: parent.width
                                    height: 56
                                    first: !fr.prev || fr.newGroup
                                    last: fr.index === root.items.length - 1 || root.items[fr.index + 1].group !== fr.modelData.group
                                    selected: !!root.sel && root.sel.oid === fr.modelData.oid
                                    onClicked: root.pick(fr.modelData.oid)
                                    DIcon { id: ic; anchors.verticalCenter: parent.verticalCenter; name: root.kindIcon(fr.modelData.kind); color: lr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                                    StyledText {
                                        anchors.left: ic.right
                                        anchors.leftMargin: Ui.spacingM
                                        anchors.right: rowCtrls.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: fr.modelData.title || fr.modelData.kind
                                        opacity: fr.modelData.enabled ? 1 : 0.6
                                        color: lr.selected ? Theme.onSecondaryContainer : Theme.onSurface
                                    }
                                    Row {
                                        id: rowCtrls
                                        anchors.right: parent.right
                                        anchors.rightMargin: -Ui.spacingS
                                        anchors.verticalCenter: parent.verticalCenter
                                        DToggle {
                                            visible: !!fr.modelData.canToggle
                                            anchors.verticalCenter: parent.verticalCenter
                                            scale: 0.8
                                            checked: !!fr.modelData.enabled
                                            onToggled: on => Roon.muse("setDspItemEnabled", { oid: fr.modelData.oid, on: on })
                                        }
                                        DIconButton {
                                            id: rowMore
                                            visible: fr.movable || !!fr.modelData.canRemove
                                            icon: "more_vert"
                                            tooltip: "More"
                                            buttonSize: 36
                                            anchors.verticalCenter: parent.verticalCenter
                                            onClicked: rowMenu.open()
                                            DMenu {
                                                id: rowMenu
                                                y: parent.height + 2
                                                x: parent.width - width
                                                items: {
                                                    const l = [];
                                                    if (fr.movable) {
                                                        l.push({ text: "Move up", icon: "arrow_upward", action: "up", enabled: !!fr.modelData.canMoveUp });
                                                        l.push({ text: "Move down", icon: "arrow_downward", action: "down", enabled: !!fr.modelData.canMoveDown });
                                                    }
                                                    if (fr.modelData.canRemove)
                                                        l.push({ text: "Remove filter", icon: "delete", action: "remove" });
                                                    return l;
                                                }
                                                onTriggered: a => {
                                                    if (a === "remove") Roon.muse("dspRemoveItem", { oid: fr.modelData.oid });
                                                    else Roon.muse("dspMoveItem", { oid: fr.modelData.oid, dir: a });
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                DButton {
                    id: addBtn
                    anchors.bottom: parent.bottom
                    variant: "tonal"
                    iconName: "add"
                    text: "Add filter"
                    onClicked: addFilter.open()
                }
            }

            // Editor
            Item {
                id: editPane
                visible: !root.narrow || root.showEditor
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.left: root.narrow ? parent.left : listPane.right
                anchors.leftMargin: root.narrow ? 0 : Ui.spacingL
                Item {
                    id: editHead
                    width: parent.width
                    height: 48
                    visible: !!root.sel
                    DIconButton { id: back; visible: root.narrow; icon: "arrow_back"; tooltip: "Back"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.showEditor = false }
                    StyledText {
                        anchors.left: back.visible ? back.right : parent.left
                        anchors.leftMargin: back.visible ? Ui.spacingS : Ui.spacingS
                        anchors.right: editSw.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.sel ? root.sel.title || root.sel.kind : ""
                        font.pixelSize: Ui.fontSizeXLarge
                    }
                    DToggle {
                        id: editSw
                        visible: !!root.sel && !!root.sel.canToggle
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: !!root.sel && !!root.sel.enabled
                        onToggled: on => Roon.muse("setDspItemEnabled", { oid: root.sel.oid, on: on })
                    }
                }
                Flickable {
                    id: editFlick
                    anchors.top: editHead.bottom
                    anchors.bottom: parent.bottom
                    width: parent.width
                    clip: true
                    contentHeight: editCol.implicitHeight + Ui.spacingL
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    SmoothWheel {}
                    Column {
                        id: editCol
                        width: editFlick.width - 12
                        spacing: Ui.spacingM
                        StyledText {
                            visible: !!root.sel && !!root.sel.description
                            width: parent.width
                            leftPadding: Ui.spacingS
                            text: root.sel ? root.sel.description || "" : ""
                            color: Theme.onSurfaceVariant
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                        }
                        MuseControls {
                            width: parent.width
                            controls: root.sel ? root.sel.controls || [] : []
                            skipProps: root.sel && root.sel.kind === "peq" ? ["ShowAllChannels"] : []
                        }
                        Loader {
                            id: kindLoader
                            width: parent.width
                            active: !!root.sel
                            sourceComponent: {
                                switch (root.sel ? root.sel.kind : "") {
                                case "src": return srcComp;
                                case "speakerSetup": return speakerComp;
                                case "convolution": return convComp;
                                case "parametricEq": return eqComp;
                                case "peq": return peqComp;
                                case "headphoneEq": return hpComp;
                                default: return null;
                                }
                            }
                        }
                        // Kinds the page has no editor for (Radiance, Audeze, Sonarworks, anything new):
                        // the title and the switch above are all Roon shows too.
                        StyledText {
                            visible: !!root.sel && ["headroom", "crossfeed", "src", "speakerSetup", "convolution", "parametricEq", "peq", "headphoneEq"].indexOf(root.sel.kind) < 0 && (root.sel.controls || []).length === 0
                            width: parent.width
                            leftPadding: Ui.spacingS
                            text: "There is nothing else to set for this filter."
                            color: Theme.onSurfaceVariant
                        }
                    }
                }
                Component { id: srcComp; SrcRules { width: kindLoader.width; rules: root.sel ? root.sel.rules || [] : [] } }
                Component { id: speakerComp; SpeakerSetupEditor { width: kindLoader.width; item: root.sel } }
                Component { id: convComp; ConvolutionEditor { width: kindLoader.width; item: root.sel } }
                Component {
                    id: eqComp
                    ParametricEqEditor {
                        width: kindLoader.width
                        spec: root.sel ? root.sel.spec : null
                        eqOid: root.sel ? root.sel.subOid : ""
                        eqPresets: root.cfg ? root.cfg.eqPresets || [] : []
                    }
                }
                Component { id: peqComp; PeqEditor { width: kindLoader.width; item: root.sel; openAll: root.peqOpenAll } }
                Component { id: hpComp; HeadphoneEqEditor { width: kindLoader.width; item: root.sel } }
            }
        }
    }

    // --- dialogs --------------------------------------------------------------------------------
    TextPrompt {
        id: savePreset
        heading: "Save preset"
        label: "Preset name"
        emptyError: "Enter a name for your preset"
        onAccepted: text => Roon.muse("dspSavePreset", { name: text })
    }
    PresetManager {
        id: managePresets
        heading: "Manage presets"
        presets: root.cfg ? root.cfg.presets || [] : []
        onRename: (oid, name) => Roon.muse("dspRenamePreset", { oid: oid, name: name })
        onRemove: oid => Roon.muse("dspDeletePreset", { oid: oid })
    }
    ConfirmDialog {
        id: loadConfirm
        property string target
        heading: "Load preset?"
        message: "This will replace the configuration for MUSE with the selected preset. It cannot be undone."
        confirmText: "Load"
        onConfirmed: Roon.muse("loadDspPreset", { oid: target })
    }
    ConfirmDialog {
        id: resetConfirm
        heading: "Are you sure?"
        message: "This will reset MUSE for this zone back to the default settings. It cannot be undone."
        confirmText: "Reset"
        onConfirmed: Roon.muse("dspReset")
    }
    DDialog {
        id: addFilter
        heading: "Add filter"
        bodySpacing: 2
        Repeater {
            model: root.cfg ? root.cfg.addTypes || [] : []
            delegate: ListRow {
                required property var modelData
                required property int index
                width: addFilter.width - Ui.spacingXL * 2
                height: 56
                first: index === 0
                last: index === (root.cfg.addTypes || []).length - 1
                onClicked: { addFilter.close(); Roon.muse("dspAddItem", { type: modelData.value }); }
                DIcon { id: ai; anchors.verticalCenter: parent.verticalCenter; name: root.kindIcon(modelData.value) }
                StyledText { anchors.left: ai.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; font.pixelSize: Ui.fontSizeLarge }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: addFilter.close() } ]
    }
}
