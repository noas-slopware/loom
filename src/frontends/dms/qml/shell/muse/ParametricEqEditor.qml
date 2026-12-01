import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's parametric EQ editor: the frequency response with a draggable dot per band, pre-gain,
// the band list and the selected band's type / frequency / gain / Q / slope, Add band, and the
// saved EQs menu. It works on a local copy of the spec (`work`, re-seeded whenever the Core's
// spec changes) and sends the WHOLE spec with dspSetSpec after every edit; drags send once on
// release. Used by the Parametric EQ filter and by PEQ's parametric operations.
Column {
    id: root
    property var spec
    property string eqOid
    property var eqPresets: []
    property bool presetMenu: true
    property var work: ({ bands: [], gainDb: 0 })
    property int sel: 0
    readonly property var bands: work.bands || []
    readonly property var band: bands[sel] || null
    readonly property var bandColors: ["#E02954", "#E6BB72", "#57C6B9", "#5D9CE1", "#9D88EE", "#E78FB3", "#7FB069", "#F29E4C", "#4DB6E5", "#C47ED9"]
    readonly property var typeOptions: [
        { value: "equalize_frequency", label: "Peak/dip" },
        { value: "low_shelf", label: "Low shelf" },
        { value: "high_shelf", label: "High shelf" },
        { value: "low_pass", label: "Low pass" },
        { value: "high_pass", label: "High pass" },
        { value: "band_pass", label: "Band pass" },
        { value: "band_stop", label: "Band stop" }
    ]
    readonly property var slopeOptions: [1, 2, 3, 4, 5, 6].map(n => ({ value: n, label: (n * 6) + " dB/Octave" }))
    spacing: Ui.spacingM

    function clone(o) { return JSON.parse(JSON.stringify(o)); }
    function has(v) { return v !== null && v !== undefined; }
    function reseed() {
        const s = spec ? clone(spec) : { bands: [], gainDb: 0 };
        if (!s.bands) s.bands = [];
        work = s;
        if (sel >= s.bands.length)
            sel = 0;
    }
    onSpecChanged: reseed()
    Component.onCompleted: reseed()
    function send(s) { Roon.muse("dspSetSpec", { oid: eqOid, spec: s, apply: true }); }
    function edit(fn) {
        const s = clone(work);
        fn(s);
        work = s;
        send(s);
    }
    function typeLabel(t) {
        for (const o of typeOptions)
            if (o.value === t)
                return o.label;
        return t;
    }
    function hasGain(t) { return t === "equalize_frequency" || t === "low_shelf" || t === "high_shelf"; }
    function hasQ(t) { return hasGain(t) || t === "band_pass" || t === "band_stop"; }
    function hasSlope(t) { return t === "low_pass" || t === "high_pass"; }
    function defaultsFor(type, old) {
        const f = has(old.frequency) ? old.frequency : 1000;
        if (hasGain(type))
            return { type: type, frequency: f, gainDb: has(old.gainDb) ? old.gainDb : 0, q: has(old.q) ? old.q : 1, order: null };
        if (hasSlope(type))
            return { type: type, frequency: f, gainDb: null, q: null, order: has(old.order) ? old.order : 1 };
        return { type: type, frequency: f, gainDb: null, q: has(old.q) ? old.q : 1, order: null };
    }
    function clampF(f) { return Math.max(20, Math.min(22000, f)); }
    function roundF(f) { return f >= 100 ? Math.round(f) : Math.round(f * 10) / 10; }

    // --- the response: Roon's band maths (RBJ biquads, Butterworth passes) summed in dB ---------
    function bandDb(b, f) {
        if (!b || !b.enabled)
            return 0;
        const fs = 48000, w0 = 2 * Math.PI * b.frequency / fs, w = 2 * Math.PI * f / fs;
        const cs = Math.cos(w0), sn = Math.sin(w0);
        const q = has(b.q) && b.q > 0 ? b.q : 1;
        const alpha = sn / (2 * q);
        let b0, b1, b2, a0, a1, a2;
        const A = Math.pow(10, (has(b.gainDb) ? b.gainDb : 0) / 40);
        switch (b.type) {
        case "equalize_frequency":
            b0 = 1 + alpha * A; b1 = -2 * cs; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cs; a2 = 1 - alpha / A;
            break;
        case "low_shelf": {
            const t = 2 * Math.sqrt(A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cs + t); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - t);
            a0 = (A + 1) + (A - 1) * cs + t; a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - t;
            break;
        }
        case "high_shelf": {
            const t = 2 * Math.sqrt(A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cs + t); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - t);
            a0 = (A + 1) - (A - 1) * cs + t; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - t;
            break;
        }
        case "band_pass":
            b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cs; a2 = 1 - alpha;
            break;
        case "band_stop":
            b0 = 1; b1 = -2 * cs; b2 = 1; a0 = 1 + alpha; a1 = -2 * cs; a2 = 1 - alpha;
            break;
        case "low_pass": {
            const n = has(b.order) ? b.order : 1;
            return -10 * Math.log10(1 + Math.pow(f / b.frequency, 2 * n));
        }
        case "high_pass": {
            const n = has(b.order) ? b.order : 1;
            return -10 * Math.log10(1 + Math.pow(b.frequency / f, 2 * n));
        }
        default:
            return 0;
        }
        const cw = Math.cos(w), c2 = Math.cos(2 * w), sw = Math.sin(w), s2 = Math.sin(2 * w);
        const nr = b0 + b1 * cw + b2 * c2, ni = -(b1 * sw + b2 * s2);
        const dr = a0 + a1 * cw + a2 * c2, di = -(a1 * sw + a2 * s2);
        return 10 * Math.log10((nr * nr + ni * ni) / (dr * dr + di * di));
    }
    function totalDb(f) {
        let t = has(work.gainDb) ? work.gainDb : 0;
        for (const b of bands)
            t += bandDb(b, f);
        return t;
    }
    // Dots sit on the curve's own height at their frequency for gain bands, on 0 dB otherwise.
    readonly property real autoRange: {
        let m = Math.abs(has(work.gainDb) ? work.gainDb : 0);
        for (const b of bands)
            if (has(b.gainDb))
                m = Math.max(m, Math.abs(b.gainDb) + Math.abs(has(work.gainDb) ? work.gainDb : 0));
        return Math.max(12, Math.ceil((m + 3) / 6) * 6);
    }
    readonly property real yMax: has(work.yMaxDb) ? work.yMaxDb : autoRange
    readonly property real yMin: has(work.yMinDb) ? work.yMinDb : -autoRange

    // --- toolbar ----------------------------------------------------------------------------
    Row {
        width: parent.width
        spacing: Ui.spacingS
        StyledText {
            width: parent.width - presetBtn.width - Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: "Frequency response"
            font.pixelSize: Ui.fontSizeMedium
            font.weight: Ui.fontWeightMedium
            color: Theme.primary
        }
        DButton {
            id: presetBtn
            visible: root.presetMenu
            variant: "tonal"
            iconName: "bookmarks"
            text: "Presets"
            buttonHeight: Ui.buttonHeightXS
            anchors.verticalCenter: parent.verticalCenter
            onClicked: presetMenuPopup.open()
            DMenu {
                id: presetMenuPopup
                y: parent.height + 2
                x: parent.width - width
                items: {
                    const l = (root.eqPresets || []).map(p => ({ text: p.name, icon: "equalizer", action: "load:" + p.oid }));
                    if (l.length) l.push({ separator: true });
                    l.push({ text: "Save EQ as", icon: "save", action: "save" });
                    if ((root.eqPresets || []).length) l.push({ text: "Manage presets", icon: "edit", action: "manage" });
                    return l;
                }
                onTriggered: a => {
                    if (a.startsWith("load:")) Roon.muse("dspEqLoadPreset", { oid: root.eqOid, preset: a.substring(5) });
                    else if (a === "save") saveEq.ask("");
                    else if (a === "manage") manager.open();
                }
            }
        }
    }

    // --- the graph --------------------------------------------------------------------------
    Rectangle {
        id: graph
        width: parent.width
        height: 240
        radius: Theme.radius("l")
        color: Theme.surfaceContainerLow
        readonly property real padL: 44
        readonly property real padR: 14
        readonly property real padT: 14
        readonly property real padB: 26
        readonly property real plotW: width - padL - padR
        readonly property real plotH: height - padT - padB
        readonly property real logSpan: Math.log(22000 / 20)
        function fx(f) { return padL + Math.log(Math.max(20, f) / 20) / logSpan * plotW; }
        function gy(db) { return padT + (root.yMax - db) / Math.max(0.1, root.yMax - root.yMin) * plotH; }
        function xf(x) { return 20 * Math.exp(Math.max(0, Math.min(1, (x - padL) / plotW)) * logSpan); }
        function yg(y) { return root.yMax - (y - padT) / plotH * (root.yMax - root.yMin); }

        Canvas {
            id: cv
            anchors.fill: parent
            renderTarget: Canvas.Image
            Connections {
                target: root
                function onWorkChanged() { cv.requestPaint(); }
            }
            Connections {
                target: Theme
                function onPaletteChanged() { cv.requestPaint(); }
            }
            onWidthChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                const g = graph;
                ctx.font = "11px sans-serif";
                ctx.textBaseline = "middle";
                // dB grid
                const step = (root.yMax - root.yMin) > 36 ? 12 : (root.yMax - root.yMin) > 18 ? 6 : 3;
                ctx.lineWidth = 1;
                for (let d = Math.ceil(root.yMin / step) * step; d <= root.yMax + 0.001; d += step) {
                    const y = Math.round(g.gy(d)) + 0.5;
                    ctx.strokeStyle = d === 0 ? Qt.rgba(0.5, 0.5, 0.5, 0.55) : Qt.rgba(0.5, 0.5, 0.5, 0.2);
                    ctx.beginPath(); ctx.moveTo(g.padL, y); ctx.lineTo(g.padL + g.plotW, y); ctx.stroke();
                    ctx.fillStyle = Theme.onSurfaceVariant;
                    ctx.textAlign = "right";
                    ctx.fillText(d + "", g.padL - 6, y);
                }
                // frequency grid
                ctx.textAlign = "center";
                ctx.textBaseline = "alphabetic";
                for (const f of [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000]) {
                    const x = Math.round(g.fx(f)) + 0.5;
                    ctx.strokeStyle = Qt.rgba(0.5, 0.5, 0.5, 0.2);
                    ctx.beginPath(); ctx.moveTo(x, g.padT); ctx.lineTo(x, g.padT + g.plotH); ctx.stroke();
                    ctx.fillStyle = Theme.onSurfaceVariant;
                    ctx.fillText(f >= 1000 ? (f / 1000) + "k" : f + "", x, g.height - 8);
                }
                // the response
                ctx.save();
                ctx.beginPath(); ctx.rect(g.padL, g.padT, g.plotW, g.plotH); ctx.clip();
                ctx.lineWidth = 2.5;
                ctx.lineJoin = "round";
                ctx.strokeStyle = Theme.primary;
                ctx.beginPath();
                const n = 160;
                for (let i = 0; i <= n; i++) {
                    const f = 20 * Math.exp(i / n * g.logSpan);
                    const x = g.fx(f), y = g.gy(root.totalDb(f));
                    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                }
                ctx.stroke();
                ctx.restore();
            }
        }
        // band dots
        Repeater {
            model: root.bands.length
            delegate: Rectangle {
                id: dot
                required property int index
                readonly property var b: root.bands[index] || ({})
                readonly property bool picked: root.sel === index
                width: picked ? 26 : 20
                height: width
                radius: width / 2
                x: graph.fx(b.frequency || 1000) - width / 2
                y: graph.gy(root.has(b.gainDb) ? b.gainDb + (root.has(root.work.gainDb) ? root.work.gainDb : 0) : (root.has(root.work.gainDb) ? root.work.gainDb : 0)) - height / 2
                color: root.bandColors[index % root.bandColors.length]
                opacity: b.enabled ? 1 : 0.4
                border.width: 2
                border.color: picked ? Theme.onSurface : Theme.surfaceContainerLow
                Accessible.role: Accessible.Slider
                Accessible.name: "Band " + (index + 1)
                StyledText {
                    anchors.centerIn: parent
                    text: dot.index + 1
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    color: "#1b1b1b"
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -5
                    preventStealing: true
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onPressed: root.sel = dot.index
                    onPositionChanged: mouse => {
                        if (!pressed)
                            return;
                        const p = mapToItem(graph, mouse.x, mouse.y);
                        const s = root.clone(root.work);
                        const bb = s.bands[dot.index];
                        bb.frequency = root.roundF(root.clampF(graph.xf(p.x)));
                        if (root.hasGain(bb.type))
                            bb.gainDb = Math.round(Math.max(-24, Math.min(24, graph.yg(p.y) - (root.has(s.gainDb) ? s.gainDb : 0))) * 10) / 10;
                        root.work = s;
                    }
                    onReleased: root.send(root.work)
                }
            }
        }
        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Ui.spacingXS
            DIconButton {
                icon: "zoom_in"
                tooltip: "Zoom in"
                buttonSize: 32
                iconSize: 20
                enabled: root.yMax - root.yMin > 6
                onClicked: root.edit(s => { const r = Math.max(3, (root.yMax - root.yMin) / 4); s.yMaxDb = r; s.yMinDb = -r; })
            }
            DIconButton {
                icon: "zoom_out"
                tooltip: "Zoom out"
                buttonSize: 32
                iconSize: 20
                enabled: root.yMax - root.yMin < 96
                onClicked: root.edit(s => { const r = Math.min(48, (root.yMax - root.yMin)); s.yMaxDb = r; s.yMinDb = -r; })
            }
        }
    }

    // --- pre-gain --------------------------------------------------------------------------
    Item {
        width: parent.width
        height: 44
        StyledText { id: pgLabel; anchors.verticalCenter: parent.verticalCenter; text: "Pre-gain"; font.weight: Ui.fontWeightMedium }
        DSlider {
            anchors.left: pgLabel.right
            anchors.leftMargin: Ui.spacingL
            anchors.right: pgField.left
            anchors.rightMargin: Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            from: -12
            to: 12
            value: root.has(root.work.gainDb) ? root.work.gainDb : 0
            onMoved: v => { const s = root.clone(root.work); s.gainDb = Math.round(v * 10) / 10; root.work = s; }
            onReleased: v => root.send(root.work)
        }
        NumberField {
            id: pgField
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            from: -12; to: 12; step: 0.5; unit: "dB"
            value: root.has(root.work.gainDb) ? root.work.gainDb : 0
            onCommit: v => root.edit(s => { s.gainDb = v; })
        }
    }

    // --- band chips + Add band --------------------------------------------------------------
    Flow {
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.bands.length
            delegate: Rectangle {
                id: chip
                required property int index
                readonly property var b: root.bands[index] || ({})
                height: 32
                width: chipRow.implicitWidth + Ui.spacingM * 2
                radius: Theme.radius("s")
                color: root.sel === index ? Theme.secondaryContainer : "transparent"
                border.width: root.sel === index ? 0 : 1
                border.color: Theme.outlineVariant
                opacity: b.enabled ? 1 : 0.55
                Row {
                    id: chipRow
                    anchors.centerIn: parent
                    spacing: Ui.spacingS
                    Rectangle { width: 10; height: 10; radius: 5; color: root.bandColors[chip.index % root.bandColors.length]; anchors.verticalCenter: parent.verticalCenter }
                    StyledText { text: "Band " + (chip.index + 1); font.weight: Ui.fontWeightMedium; color: root.sel === chip.index ? Theme.onSecondaryContainer : Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                }
                StateLayer { stateColor: Theme.onSurfaceVariant; hovered: chipMouse.containsMouse; pressed: chipMouse.pressed }
                MouseArea { id: chipMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.sel = chip.index }
            }
        }
        DButton {
            variant: "tonal"
            iconName: "add"
            text: "Add band"
            buttonHeight: Ui.buttonHeightXS
            onClicked: {
                root.edit(s => s.bands.push({ type: "equalize_frequency", frequency: 1000, gainDb: 0, q: 1, order: null, enabled: true }));
                root.sel = root.bands.length - 1;
            }
        }
    }

    // --- the selected band ------------------------------------------------------------------
    Column {
        id: bandCol
        width: parent.width
        visible: !!root.band
        spacing: 2
        component BandRow: ListRow {
            property alias label: lab.text
            property alias controlItem: slot.data
            property bool isFirst: false
            property bool isLast: false
            width: bandCol.width
            height: 56
            interactive: false
            first: isFirst
            last: isLast
            restColor: Theme.surfaceContainerLow
            StyledText { id: lab; anchors.verticalCenter: parent.verticalCenter; width: 96; font.pixelSize: Ui.fontSizeMedium }
            Item { id: slot; anchors.left: lab.right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; height: 48 }
        }
        BandRow {
            isFirst: true
            label: "Type"
            controlItem: [
                ChoiceField {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(260, parent.width - 120)
                    options: root.typeOptions
                    value: root.band ? root.band.type : ""
                    onChoose: v => root.edit(s => { const o = s.bands[root.sel]; const keep = o.enabled; s.bands[root.sel] = Object.assign(root.defaultsFor(v, o), { enabled: keep }); })
                },
                DToggle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: !!(root.band && root.band.enabled)
                    onToggled: on => root.edit(s => { s.bands[root.sel].enabled = on; })
                }
            ]
        }
        StyledText {
            visible: !!root.band && root.band.type === "equalize_frequency"
            width: parent.width
            leftPadding: Ui.spacingL
            rightPadding: Ui.spacingL
            topPadding: Ui.spacingXS
            bottomPadding: Ui.spacingXS
            text: "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        BandRow {
            label: "Frequency"
            controlItem: [
                DSlider {
                    id: fSlider
                    anchors.left: parent.left
                    anchors.right: fNum.left
                    anchors.rightMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    from: Math.log(20)
                    to: Math.log(22000)
                    value: root.band ? Math.log(root.clampF(root.band.frequency)) : from
                    onMoved: v => { const s = root.clone(root.work); s.bands[root.sel].frequency = root.roundF(root.clampF(Math.exp(v))); root.work = s; }
                    onReleased: v => root.send(root.work)
                },
                NumberField {
                    id: fNum
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    steppers: false
                    width: 112
                    from: 20; to: 22000; step: 1; decimals: 0; unit: "Hz"
                    value: root.band ? root.band.frequency : 1000
                    onCommit: v => root.edit(s => { s.bands[root.sel].frequency = v; })
                }
            ]
        }
        BandRow {
            visible: !!root.band && root.hasGain(root.band.type)
            height: visible ? 56 : 0
            label: "Gain"
            controlItem: [
                NumberField {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    from: -24; to: 24; step: 0.5; decimals: 1; unit: "dB"
                    value: root.band && root.has(root.band.gainDb) ? root.band.gainDb : 0
                    onCommit: v => root.edit(s => { s.bands[root.sel].gainDb = v; })
                }
            ]
        }
        BandRow {
            visible: !!root.band && root.hasQ(root.band.type)
            height: visible ? 56 : 0
            label: "Q"
            controlItem: [
                NumberField {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    from: 0.01; to: 100; step: 0.1; decimals: 2
                    value: root.band && root.has(root.band.q) ? root.band.q : 1
                    onCommit: v => root.edit(s => { s.bands[root.sel].q = v; })
                }
            ]
        }
        BandRow {
            visible: !!root.band && root.hasSlope(root.band.type)
            height: visible ? 56 : 0
            label: "Slope"
            controlItem: [
                ChoiceField {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    fieldWidth: 200
                    options: root.slopeOptions
                    value: root.band && root.has(root.band.order) ? root.band.order : 1
                    onChoose: v => root.edit(s => { s.bands[root.sel].order = v; })
                }
            ]
        }
        BandRow {
            isLast: true
            label: ""
            controlItem: [
                DButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "outlined"
                    iconName: "delete"
                    text: "Remove band"
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: removeBand.open()
                }
            ]
        }
    }

    ConfirmDialog {
        id: removeBand
        heading: "Remove band?"
        message: "Are you sure you want to remove this band? All changes to this band will be lost."
        confirmText: "Remove"
        onConfirmed: root.edit(s => { s.bands.splice(root.sel, 1); root.sel = Math.max(0, Math.min(root.sel, s.bands.length - 1)); })
    }
    TextPrompt {
        id: saveEq
        heading: "Save EQ as"
        label: "EQ name"
        emptyError: "Enter a name for your preset"
        onAccepted: text => Roon.muse("dspEqSavePreset", { oid: root.eqOid, name: text })
    }
    PresetManager {
        id: manager
        heading: "Manage presets"
        presets: root.eqPresets || []
        canLoad: true
        renameHeading: "Rename EQ"
        renameLabel: "New preset name"
        onLoadPreset: oid => Roon.muse("dspEqLoadPreset", { oid: root.eqOid, preset: oid })
        onRename: (oid, name) => Roon.muse("dspEqRenamePreset", { oid: oid, name: name })
        onRemove: oid => Roon.muse("dspEqDeletePreset", { oid: oid })
    }
}
