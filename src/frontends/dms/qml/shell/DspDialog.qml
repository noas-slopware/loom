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
    // The logo shows Roon's intro instead of an editor; the EQ editors can take the whole width (Esc leaves).
    property bool intro: false
    property bool expanded: false
    function showIntro() { intro = true; expanded = false; selOid = ""; showEditor = true; }
    readonly property var sel: {
        if (intro)
            return null;
        for (const i of items)
            if (i.oid === selOid)
                return i;
        return narrow ? null : (items.length ? items[0] : null);
    }
    // Kinds with an editor of their own (settings_dsp.broo:4354-4367); any other kind shows the intro.
    readonly property var panelKinds: ["src", "speakerSetup", "peq", "parametricEq", "crossfeed", "audezePresets", "audezeSpatializer", "convolution", "radiance", "headphoneEq", "headroom"]
    readonly property bool introCard: intro || (!!sel && panelKinds.indexOf(sel.kind) < 0)
    readonly property bool canExpand: !narrow && !!sel && (sel.kind === "parametricEq" || sel.kind === "peq")
    Shortcut { sequence: "Escape"; enabled: root.visible && root.expanded; onActivated: root.expanded = false }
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
    // Roon's description paragraphs (split by a blank line) with the named words linked.
    function linkify(text, links) {
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        let html = esc(text);
        for (const l of links || [])
            if (l && l.text && l.url)
                html = html.replace(esc(l.text), '<a href="' + l.url + '">' + esc(l.text) + '</a>');
        return html.split(/\n\s*\n/).join("<br><br>").replace(/\n/g, "<br>");
    }
    function pick(oid) { intro = false; selOid = oid; showEditor = true; }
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
    closePolicy: expanded ? Popup.NoAutoClose : Popup.CloseOnEscape
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
    onAboutToShow: { Roon.loadZoneDsp(); showEditor = false; expanded = false; }
    // Screenshot hooks (Ui.cHook, set by qml/ShotsC.qml before opening).
    onOpened: if (Ui.cHook !== "") hookTimer.start()
    Timer { id: hookTimer; interval: 500; onTriggered: root.runHook(Ui.cHook) }
    function runHook(h) {
        const ed = kindLoader.item;
        switch (h) {
        case "intro": showIntro(); break;
        case "presetmenu": presetMenu.open(); break;
        case "rename": renamePreset.target = cfg.presets[0].oid; renamePreset.ask(cfg.presets[0].name); break;
        case "overwrite": savePreset.ask(cfg.presets[1].name); savePreset.submit(); break;
        case "endpoint": endpointMenu.open(); break;
        case "expand": expanded = true; break;
        default: if (ed && ed.hook) ed.hook(h);
        }
    }

    contentItem: Item {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        // --- header: MUSE, the endpoint picker, close ---------------------------------------
        Item {
            id: header
            readonly property real hPad: root.narrow ? Ui.spacingL : Ui.spacingXL
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 80
            Column {
                anchors.left: parent.left
                anchors.leftMargin: header.hPad
                anchors.right: headerRight.left
                anchors.rightMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                // Roon's logo: tapping it brings back the intro.
                StyledText {
                    text: "MUSE"
                    font.pixelSize: Ui.fontSizeXXLarge
                    font.weight: Ui.fontWeightBold
                    color: logoMouse.containsMouse ? Theme.primary : Theme.onSurface
                    MouseArea { id: logoMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.showIntro() }
                }
                StyledText { width: parent.width; text: "Precision audio control"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
            Row {
                id: headerRight
                anchors.right: parent.right
                anchors.rightMargin: header.hPad - (40 - Ui.iconSize) / 2
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                // A grouped zone: Roon's "Grouped zone" block, the endpoint whose MUSE is shown, its name editable.
                Column {
                    visible: root.endpoints.length > 1
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { text: "Grouped zone"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    Row {
                        spacing: 2
                        DButton {
                            id: endpointBtn
                            variant: "tonal"
                            iconName: "speaker_group"
                            text: root.endpointName() || "Unnamed"
                            buttonHeight: Ui.buttonHeightXS
                            maximumWidth: root.narrow ? 150 : 260
                            onClicked: endpointMenu.open()
                            DMenu {
                                id: endpointMenu
                                y: parent.height + 2
                                x: parent.width - width
                                items: root.endpoints.map(e => ({ text: e.name || "Unnamed", action: e.oid, checked: e.oid === root.dsp.endpoint }))
                                onTriggered: a => Roon.muse("dspSelectEndpoint", { oid: a })
                            }
                        }
                        DIconButton { icon: "edit"; tooltip: "Rename"; buttonSize: 32; onClicked: renameEndpoint.ask(root.endpointName()) }
                    }
                    // The endpoint's audio device line (settings_dsp.broo:4247-4289): the device name, model or address by type.
                    StyledText {
                        readonly property var ep: root.endpoints.find(e => e.oid === root.dsp.endpoint) || ({})
                        visible: !!ep.device
                        text: ep.device || ""
                        width: Math.min(implicitWidth, root.narrow ? 150 : 260)
                        elide: Text.ElideRight
                        font.pixelSize: Ui.fontSizeSmall
                        color: Theme.onSurfaceVariant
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
            anchors.leftMargin: header.hPad
            anchors.rightMargin: header.hPad
            spacing: Ui.spacingS
            height: visible ? implicitHeight : 0
            StyledText { height: Ui.buttonHeightXS; verticalAlignment: Text.AlignVCenter; text: "Presets"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            DButton {
                id: presetBtn
                variant: "tonal"
                iconName: "arrow_drop_down"
                text: (root.cfg && root.cfg.activePreset ? root.cfg.activePreset.name : "No preset set") + (root.cfg && root.cfg.activePresetIsModified ? "*" : "")
                buttonHeight: Ui.buttonHeightXS
                maximumWidth: 360
                onClicked: presetMenu.open()
                PresetMenu {
                    id: presetMenu
                    y: parent.height + 2
                    presets: (root.cfg && root.cfg.presets) || []
                    activeOid: root.cfg && root.cfg.activePreset ? root.cfg.activePreset.oid : ""
                    topItems: root.cfg && root.cfg.activePreset && root.cfg.activePresetIsModified ? [{ text: "Save", action: "save" }, { text: "Revert", action: "revert" }] : []
                    onTopTriggered: a => Roon.muse(a === "save" ? "dspSaveActive" : "dspRevert")
                    // Roon asks only when the loaded config has unsaved changes.
                    onLoad: oid => { if (root.cfg && root.cfg.activePresetIsModified) { loadConfirm.target = oid; loadConfirm.open(); } else Roon.muse("loadDspPreset", { oid: oid }); }
                    onEdit: (oid, name) => { renamePreset.target = oid; renamePreset.ask(name); }
                    onSaveAs: savePreset.ask("")
                }
            }
            DButton { visible: !!(root.cfg && root.cfg.activePresetIsModified); variant: "text"; text: "Save"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspSaveActive") }
            DButton { visible: !!(root.cfg && root.cfg.activePresetIsModified); variant: "text"; text: "Revert"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspRevert") }
            DButton { variant: "text"; text: "Save preset as..."; buttonHeight: Ui.buttonHeightXS; onClicked: savePreset.ask("") }
            DButton { variant: "text"; text: "Manage presets"; buttonHeight: Ui.buttonHeightXS; onClicked: managePresets.open() }
            DButton { visible: !!(root.cfg && root.cfg.isApplyPending); variant: "filled"; text: "Apply changes"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspApply") }
            DIconButton {
                id: overflow
                icon: "more_vert"
                tooltip: "More"
                buttonSize: Ui.buttonHeightXS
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
        Item {
            visible: !root.ready
            anchors.top: header.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Ui.spacingXL
            height: 200
            readonly property bool noZone: !Roon.currentZone || !Roon.currentZone.name
            LoadingState { anchors.fill: parent; visible: !parent.noZone && !!root.dsp.loading; text: "Loading MUSE settings…" }
            EmptyState {
                anchors.fill: parent
                visible: parent.noZone || !root.dsp.loading
                icon: "tune"
                text: parent.noZone ? "No zone selected. Select a zone to make changes to MUSE." : "This zone has no MUSE settings."
            }
        }

        // --- the signal path card, at the bottom ---------------------------------------------
        Rectangle {
            id: pathCard
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: header.hPad
            anchors.rightMargin: header.hPad
            anchors.bottomMargin: header.hPad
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
            anchors.leftMargin: header.hPad
            anchors.rightMargin: header.hPad

            // Filters
            Item {
                id: listPane
                visible: (!root.narrow || !root.showEditor) && !root.expanded
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                // Wide enough that the fixed rows' names ("Sample rate conversion") fit between the shared columns.
                width: root.narrow ? parent.width : 352
                // Headers line up with the cards under them: the left edge, and the right edge short of the scrollbar's room.
                Item {
                    id: listHead
                    width: parent.width - (listFlick.interactive ? Ui.spacingS : 0)
                    height: 48
                    StyledText { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "Filters"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; color: Theme.primary }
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
                        width: listFlick.width - (listFlick.interactive ? Ui.spacingS : 0)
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
                                    z: dragArea.drag.active ? 10 : 0
                                    // Roon's drag handle on the user's filters: drop it to move the filter (one dspMoveItem per place).
                                    // Fixed rows keep its place empty, so every row's icon, name and switch share columns.
                                    DIcon {
                                        id: grip
                                        visible: fr.movable
                                        width: Ui.iconSizeMedium
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: "drag_indicator"
                                        size: Ui.iconSizeMedium
                                        color: Theme.onSurfaceVariant
                                        MouseArea {
                                            id: dragArea
                                            anchors.fill: parent
                                            anchors.margins: -6
                                            cursorShape: Qt.SizeVerCursor
                                            drag.target: lr
                                            drag.axis: Drag.YAxis
                                            property real startY: 0
                                            onPressed: startY = lr.y
                                            onReleased: {
                                                const steps = Math.round((lr.y - startY) / 58);
                                                lr.y = startY;
                                                const userRows = root.items.filter(i => i.group === "items");
                                                const at = userRows.findIndex(i => i.oid === fr.modelData.oid);
                                                const to = Math.max(0, Math.min(userRows.length - 1, at + steps));
                                                for (let k = 0; k < Math.abs(to - at); k++)
                                                    Roon.muse("dspMoveItem", { oid: fr.modelData.oid, dir: to < at ? "up" : "down" });
                                            }
                                        }
                                    }
                                    DIcon { id: ic; anchors.left: grip.right; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; name: root.kindIcon(fr.modelData.kind); color: lr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                                    StyledText {
                                        anchors.left: ic.right
                                        anchors.leftMargin: Ui.spacingM
                                        anchors.right: rowCtrls.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: fr.modelData.title || fr.modelData.kind || ""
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
                                            // a row without the menu keeps its place (the switches stay in one column)
                                            readonly property bool has: fr.movable || !!fr.modelData.canRemove
                                            opacity: has ? 1 : 0
                                            enabled: has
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
                anchors.left: root.narrow || root.expanded ? parent.left : listPane.right
                anchors.leftMargin: root.narrow || root.expanded ? 0 : Ui.spacingL
                Item {
                    id: editHead
                    width: parent.width - (editFlick.interactive ? Ui.spacingM : 0)
                    height: 48
                    visible: !!root.sel || root.intro
                    DIconButton { id: back; visible: root.narrow; icon: "arrow_back"; tooltip: "Back"; anchors.verticalCenter: parent.verticalCenter; onClicked: { root.showEditor = false; root.intro = false; } }
                    // Roon's collapse / show sidebar buttons around the EQ editors.
                    DIconButton {
                        id: expandBtn
                        visible: root.canExpand
                        anchors.left: back.visible ? back.right : parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        icon: root.expanded ? "left_panel_open" : "left_panel_close"
                        tooltip: root.expanded ? "Show filters" : "Hide filters"
                        onClicked: root.expanded = !root.expanded
                    }
                    StyledText {
                        anchors.left: expandBtn.visible ? expandBtn.right : back.visible ? back.right : parent.left
                        anchors.leftMargin: expandBtn.visible || back.visible ? Ui.spacingS : 0
                        anchors.right: editSw.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.sel ? root.sel.title || "Unknown filter" : ""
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
                        width: editFlick.width - (editFlick.interactive ? Ui.spacingM : 0)
                        spacing: Ui.spacingM
                        StyledText {
                            visible: !!root.sel && !!root.sel.description
                            width: parent.width
                            textFormat: Text.StyledText
                            text: root.sel ? root.linkify(root.sel.description || "", root.sel.descriptionLinks || []) : ""
                            linkColor: Theme.primary
                            onLinkActivated: link => Ui.openWebLink(link)
                            color: Theme.onSurfaceVariant
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                        }
                        MuseIntro { visible: root.introCard; width: parent.width }
                        MuseControls {
                            width: parent.width
                            controls: root.sel ? root.sel.controls || [] : []
                            skipProps: root.sel && root.sel.kind === "peq" ? ["ShowAllChannels"] : root.sel && root.sel.kind === "speakerSetup" ? ["InvertPhase"] : []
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
                Component { id: peqComp; PeqEditor { width: kindLoader.width; item: root.sel; openAll: root.peqOpenAll; eqPresets: root.cfg ? root.cfg.eqPresets || [] : [] } }
                Component { id: hpComp; HeadphoneEqEditor { width: kindLoader.width; item: root.sel; eqPresets: root.cfg ? root.cfg.eqPresets || [] : [] } }
            }
        }
    }

    // --- dialogs --------------------------------------------------------------------------------
    TextPrompt {
        id: renameEndpoint
        heading: "Rename"
        label: "Name"
        allowEmpty: true
        onAccepted: text => Roon.muse("dspRenameEndpoint", { oid: root.dsp.endpoint, name: text })
    }
    PresetNameDialog {
        id: savePreset
        heading: "Save preset"
        names: ((root.cfg && root.cfg.presets) || []).map(p => p.name)
        onSaved: name => Roon.muse("dspSavePreset", { name: name })
    }
    PresetNameDialog {
        id: renamePreset
        property string target
        heading: "Rename preset"
        placeholder: "New preset name"
        canDelete: true
        names: ((root.cfg && root.cfg.presets) || []).map(p => p.name)
        onSaved: name => Roon.muse("dspRenamePreset", { oid: target, name: name })
        onDeleted: Roon.muse("dspDeletePreset", { oid: target })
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
        confirmText: "Yes"
        cancelText: "No"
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
