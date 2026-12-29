import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    // Roon's popup_filter_type_picker order, names and descriptions (settings_dsp.broo, verbatim).
    readonly property var typeOptions: [
        { value: "equalize_frequency", label: "Peak/dip", description: "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters." },
        { value: "high_shelf", label: "High shelf", description: "Adjust the loudness of high frequencies, without adjusting lower frequencies." },
        { value: "low_shelf", label: "Low shelf", description: "Adjust the loudness of low frequencies, without adjusting higher frequencies." },
        { value: "high_pass", label: "High pass", description: "Preserve high frequencies and attenuate low frequencies." },
        { value: "low_pass", label: "Low pass", description: "Preserve low frequencies and attenuate high frequencies." },
        { value: "band_pass", label: "Band Pass", description: "Preserve a segment of the frequency range while attenuating higher and lower frequencies" },
        { value: "band_stop", label: "Band stop", description: "Severely attenuate part of the frequency range, without affecting higher or lower frequencies. Steep band-stop filters are sometimes referred to as \"notch\" filters." }
    ]
    readonly property var slopeOptions: [1, 2, 3, 4, 5, 6].map(n => ({ value: n, label: (n * 6) + " dB/Octave" }))
    spacing: Style.spacingM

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
        spacing: Style.spacingS
        LineText {
            width: parent.width - presetBtn.width - Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: "Frequency response"
            font.pixelSize: Style.fontSizeMedium
            font.weight: Style.fontWeightMedium
            color: Style.primary
        }
        // Roon's "Save/load EQ" link and menu_parametric_equalizer: a row loads (no confirm), its ⋮ renames or
        // deletes, "Save EQ as..." saves the current curve.
        LoomButton {
            id: presetBtn
            visible: root.presetMenu
            variant: "text"
            iconName: "arrow_drop_down"
            iconTrailing: true
            text: "Save/load EQ"
            buttonHeight: Style.buttonHeightXS
            anchors.verticalCenter: parent.verticalCenter
            onClicked: presetMenuPopup.open()
            PresetMenu {
                id: presetMenuPopup
                y: parent.height + 2
                x: parent.width - width
                presets: root.eqPresets || []
                footerText: "Save EQ as..."
                onLoad: oid => Roon.muse("dspEqLoadPreset", { oid: root.eqOid, preset: oid })
                onEdit: (oid, name) => { renameEq.get().target = oid; renameEq.get().ask(name); }
                onSaveAs: saveEq.get().ask("")
            }
        }
    }

    // --- the graph --------------------------------------------------------------------------
    Rectangle {
        id: graph
        width: parent.width
        height: 240
        radius: Style.cornerRadiusL
        color: Style.hostChipSurface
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
                    ctx.fillStyle = Style.onSurfaceVariant;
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
                    ctx.fillStyle = Style.onSurfaceVariant;
                    ctx.fillText(f >= 1000 ? (f / 1000) + "k" : f + "", x, g.height - 8);
                }
                // the response
                ctx.save();
                ctx.beginPath(); ctx.rect(g.padL, g.padT, g.plotW, g.plotH); ctx.clip();
                ctx.lineWidth = 2.5;
                ctx.lineJoin = "round";
                ctx.strokeStyle = Style.primary;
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
                border.color: picked ? Style.onSurface : Style.hostChipSurface
                Accessible.role: Accessible.Slider
                Accessible.name: "Band " + (index + 1)
                LineText {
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
            anchors.margins: Style.spacingXS
            LoomIconButton {
                iconName: "zoom_in"
                tooltipText: "Zoom in"
                buttonSize: 32
                iconSize: 20
                enabled: root.yMax - root.yMin > 6
                onClicked: root.edit(s => { const r = Math.max(3, (root.yMax - root.yMin) / 4); s.yMaxDb = r; s.yMinDb = -r; })
            }
            LoomIconButton {
                iconName: "zoom_out"
                tooltipText: "Zoom out"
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
        LineText { id: pgLabel; anchors.verticalCenter: parent.verticalCenter; text: "Pre-gain"; font.weight: Style.fontWeightMedium }
        LoomSlider {
            anchors.left: pgLabel.right
            anchors.leftMargin: Style.spacingL
            anchors.right: pgField.left
            anchors.rightMargin: Style.spacingM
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

    // --- Roon's band selector (menu_dsp_band_selector): "Band <n>" with a dropdown of every band and "Add band" ---
    function bandSummary(b) {
        const parts = [typeLabel(b.type), roundF(b.frequency || 0) + "Hz"];
        if (hasGain(b.type)) parts.push((has(b.gainDb) ? b.gainDb : 0) + "dB");
        if (hasSlope(b.type)) parts.push(((has(b.order) ? b.order : 1) * 6) + " dB/Octave");
        if (hasQ(b.type)) parts.push("Q " + (has(b.q) ? b.q : 1));
        return parts.join("  ");
    }
    LoomButton {
        id: bandBtn
        variant: "tonal"
        iconName: "arrow_drop_down"
        iconTrailing: true
        text: root.band ? "Band " + (root.sel + 1) : "Add band"
        buttonHeight: Style.buttonHeightXS
        onClicked: root.bands.length ? bandMenu.get().open() : root.openTypePicker(true)
        Lazy {
            id: bandMenu
            LoomPopup {
                id: bandMenu
                y: parent.height + 2
                padding: Style.spacingXS
                width: Math.min(380, root.width)
                contentItem: Column {
                    spacing: 2
                    Repeater {
                        model: root.bands.length
                        delegate: Rectangle {
                            id: bm
                            required property int index
                            readonly property var b: root.bands[index] || ({})
                            width: bandMenu.availableWidth
                            height: 52
                            radius: root.sel === index ? height / 2 : Style.cornerRadiusXS
                            color: root.sel === index ? Style.tertiaryContainer : "transparent"
                            StateLayer { id: bmMouse; stateColor: Style.onSurface; anchors.fill: parent; onClicked: { bandMenu.close(); root.sel = bm.index; } }
                            Rectangle { id: bmDot; x: Style.spacingM; anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: 5; color: root.bandColors[bm.index % root.bandColors.length]; opacity: bm.b.enabled ? 1 : 0.35 }
                            Column {
                                anchors.left: bmDot.right
                                anchors.leftMargin: Style.spacingM
                                anchors.right: parent.right
                                anchors.rightMargin: Style.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                LineText { width: parent.width; text: "Band " + (bm.index + 1); font.weight: Style.fontWeightMedium; color: root.sel === bm.index ? Style.onTertiaryContainer : Style.onSurface }
                                LineText { width: parent.width; text: root.bandSummary(bm.b); font.pixelSize: Style.fontSizeSmall; color: root.sel === bm.index ? Style.onTertiaryContainer : Style.onSurfaceVariant }
                            }
                        }
                    }
                    Rectangle { width: bandMenu.availableWidth; height: 9; color: "transparent"; Rectangle { anchors.centerIn: parent; width: parent.width - Style.spacingS * 2; height: 1; color: Style.outlineVariant } }
                    Rectangle {
                        width: bandMenu.availableWidth
                        height: 44
                        radius: Style.cornerRadiusXS
                        color: "transparent"
                        Row {
                            x: Style.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Style.spacingM
                            DIcon { name: "add"; size: Style.iconSizeMedium; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
                            LineText { text: "Add band"; color: Style.primary; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                        }
                        StateLayer { id: addMouse; stateColor: Style.onSurface; anchors.fill: parent; onClicked: { bandMenu.close(); root.openTypePicker(true); } }
                    }
                }
            }
        }
    }
    LineText {
        visible: root.bands.length === 0
        width: parent.width
        leftPadding: Style.spacingS
        text: "Tap above to add a band."
        color: Style.onSurfaceVariant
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
            LineText { id: lab; anchors.verticalCenter: parent.verticalCenter; width: Ui.compact ? 80 : 96; font.pixelSize: Style.fontSizeMedium }
            Item { id: slot; anchors.left: lab.right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; height: 48 }
        }
        BandRow {
            isFirst: true
            label: "Type"
            controlItem: [
                ChoiceField {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(260, parent.width - 52 - Style.spacingM)   // up to the switch (52), so a phone shows the type whole
                    options: root.typeOptions
                    value: root.band ? root.band.type : ""
                    // The field opens Roon's type picker (pictures and descriptions) instead of a bare list.
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.openTypePicker(false) }
                },
                DToggle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: !!(root.band && root.band.enabled)
                    onToggled: on => root.edit(s => { s.bands[root.sel].enabled = on; })
                }
            ]
        }
        BandRow {
            label: "Frequency"
            controlItem: [
                LoomSlider {
                    id: fSlider
                    anchors.left: parent.left
                    anchors.right: fNum.left
                    anchors.rightMargin: Style.spacingM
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
                LoomButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "outlined"
                    iconName: "delete"
                    text: "Remove band"
                    buttonHeight: Style.buttonHeightXS
                    onClicked: removeBand.get().open()
                }
            ]
        }
    }

    Lazy {
        id: removeBand
        ConfirmDialog {
            heading: "Remove band?"
            message: "Are you sure you want to remove this band? All changes to this band will be lost."
            confirmText: "Remove"
            onConfirmed: root.edit(s => { s.bands.splice(root.sel, 1); root.sel = Math.max(0, Math.min(root.sel, s.bands.length - 1)); })
        }
    }
    Lazy {
        id: saveEq
        PresetNameDialog {
            heading: "Save preset"
            names: (root.eqPresets || []).map(p => p.name)
            onSaved: name => Roon.muse("dspEqSavePreset", { oid: root.eqOid, name: name })
        }
    }
    Lazy {
        id: renameEq
        PresetNameDialog {
            property string target
            heading: "Rename EQ"
            label: "EQ name"
            placeholder: "New preset name"
            canDelete: true
            names: (root.eqPresets || []).map(p => p.name)
            onSaved: name => Roon.muse("dspEqRenamePreset", { oid: target, name: name })
            onDeleted: Roon.muse("dspEqDeletePreset", { oid: target })
        }
    }
    // Roon's popup_filter_type_picker: a picture, the name and what the type does.
    Lazy {
        id: typePicker
        LoomDialog {
            id: typePicker
            property bool adding: false
            heading: "Type"
            bodySpacing: 2
            dialogWidth: 520
            Repeater {
                model: root.typeOptions
                delegate: ListRow {
                    id: tr
                    required property var modelData
                    required property int index
                    width: typePicker.availableWidth
                    height: Math.max(72, trText.implicitHeight + Style.spacingM * 2)
                    first: index === 0
                    last: index === root.typeOptions.length - 1
                    selected: !typePicker.adding && !!root.band && root.band.type === modelData.value
                    onClicked: { typePicker.close(); root.chooseType(modelData.value, typePicker.adding); }
                    // The type's own response shape, drawn from the band maths above.
                    Canvas {
                        id: pic
                        width: 56
                        height: 36
                        anchors.verticalCenter: parent.verticalCenter
                        onPaint: {
                            const ctx = getContext("2d");
                            ctx.reset();
                            const b = Object.assign(root.defaultsFor(tr.modelData.value, {}), { enabled: true, gainDb: tr.modelData.value === "low_shelf" || tr.modelData.value === "high_shelf" || tr.modelData.value === "equalize_frequency" ? 9 : null, q: 1.4, order: 3 });
                            ctx.strokeStyle = Style.primary;
                            ctx.lineWidth = 2;
                            ctx.beginPath();
                            for (let i = 0; i <= 40; i++) {
                                const f = 20 * Math.exp(i / 40 * Math.log(22000 / 20));
                                const db = Math.max(-18, Math.min(12, root.bandDb(b, f)));
                                const y = 4 + (12 - db) / 30 * (height - 8);
                                if (i === 0) ctx.moveTo(i / 40 * width, y); else ctx.lineTo(i / 40 * width, y);
                            }
                            ctx.stroke();
                        }
                    }
                    Column {
                        id: trText
                        anchors.left: pic.right
                        anchors.leftMargin: Style.spacingL
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: tr.modelData.label; font.pixelSize: Style.fontSizeLarge; color: tr.selected ? Style.onSecondaryContainer : Style.onSurface }
                        LineText { width: parent.width; text: tr.modelData.description; color: tr.selected ? Style.onSecondaryContainer : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: typePicker.close() } ]
        }
    }
    // Screenshot hooks (DspDialog.runHook).
    function hook(h) {
        if (h === "typepicker") openTypePicker(false);
        else if (h === "bandmenu") bandMenu.get().open();
        else if (h === "eqmenu") presetMenuPopup.open();
        else if (h === "eqrename") { renameEq.get().target = eqPresets[0].oid; renameEq.get().ask(eqPresets[0].name); }
    }
    function openTypePicker(adding) { typePicker.get().adding = adding; typePicker.get().open(); }
    function chooseType(type, adding) {
        if (adding) {
            edit(s => s.bands.push(Object.assign(defaultsFor(type, {}), { enabled: true })));
            sel = bands.length - 1;
        } else {
            edit(s => { const o = s.bands[sel]; const keep = o.enabled; s.bands[sel] = Object.assign(defaultsFor(type, o), { enabled: keep }); });
        }
    }
}
