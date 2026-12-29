import QtQuick
import qs.DCommon.Widgets
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Settings

// One MUSE block of ARC's (block: eq, hpeq, crossfeed, leveling, balance, src, dsd, headroom): what it does, its switch and its
// controls. Every change applies to what plays at once.
ArcPage {
    id: page
    property string block: "eq"
    function shotPick() { picker.get().open(); }
    readonly property string key: Fmt.BLOCK_KEYS[block]
    readonly property var s: (ArcApi.muse.settings || {})[key] || ({})
    title: Fmt.BLOCK_TITLES[block] || "MUSE"
    function set(values) { ArcApi.setMuse(key, values); }

    component Choice: SettingRow {
        id: choice
        property var choices: []
        property var value
        signal chosen(var v)
        trailing: ChoiceField { fieldWidth: 280; options: Fmt.options(choice.choices); value: choice.value; onChoose: v => choice.chosen(v) }
    }

    ToggleRow {
        visible: Fmt.switchable(page.block)
        first: true
        last: true
        title: page.title
        checked: !!page.s.is_enabled
        onToggled: on => page.set({ is_enabled: on })
    }
    SettingsNote { visible: text !== ""; topPadding: Style.spacingS; bottomPadding: Style.spacingL; text: Fmt.BLOCK_HELP[page.block] || "" }
    Item { visible: page.block === "eq"; width: 1; height: Style.spacingM }
    Loader {
        width: parent.width
        sourceComponent: ({ eq: eqComp, hpeq: hpeqComp, crossfeed: crossfeedComp, leveling: levelingComp, balance: balanceComp, src: srcComp, dsd: dsdComp, headroom: headroomComp })[page.block]
    }

    // ---------------------------------------------------------------- Equalizer
    Component {
        id: eqComp
        Column {
            id: eq
            spacing: 2
            property int sel: 0
            property var preview: null       // while a dot is dragged
            readonly property var bands: page.s.bands || []
            readonly property var band: bands[sel] || ({})
            readonly property bool pass: ["low_pass", "high_pass"].indexOf(band.type) >= 0
            readonly property bool gains: !pass && ["band_pass", "band_stop"].indexOf(band.type) < 0
            function setBand(i, values) { page.set({ bands: bands.map((x, k) => k === i ? Object.assign({}, x, values) : x) }); }

            ArcEqGraph {
                width: parent.width
                radius: Style.cornerRadiusL
                bands: Fmt.graphBands(eq.preview || eq.bands)
                preGain: Number(page.s.gain_db) || 0
                selected: eq.sel
                opacity: page.s.is_enabled ? 1 : 0.6
                onBandSelected: index => eq.sel = index
                onBandDragged: (index, frequency, gain) => {
                    eq.preview = eq.bands.map((x, k) => k === index ? Object.assign({}, x, eq.gains ? { frequency: Math.round(frequency), gain_db: gain } : { frequency: Math.round(frequency) }) : x);
                }
                onBandReleased: {
                    if (eq.preview)
                        page.set({ bands: eq.preview });
                    eq.preview = null;
                }
            }
            Item {
                width: parent.width
                height: bandButtons.height + Style.spacingM * 2
                ConnectedButtonGroup {
                    id: bandButtons
                    anchors.centerIn: parent
                    value: eq.sel
                    options: eq.bands.map((b, i) => ({ text: String(i + 1), value: i, name: "Band " + (i + 1) }))
                    onSelected: v => eq.sel = v
                }
            }
            SettingsSectionLabel { text: "Band " + (eq.sel + 1) }
            ToggleRow { first: true; title: "On"; checked: eq.band.is_enabled !== false; onToggled: on => eq.setBand(eq.sel, { is_enabled: on }) }
            Choice { title: "Filter type"; choices: Fmt.BAND_TYPES; value: eq.band.type || "peak_dip"; onChosen: v => eq.setBand(eq.sel, { type: v }) }
            ArcSliderRow {
                visible: eq.gains
                label: "Gain"
                from: -24; to: 24; stepSize: 0.5
                value: Number(eq.band.gain_db) || 0
                format: v => Fmt.db(v)
                onCommitted: v => eq.setBand(eq.sel, { gain_db: v })
            }
            ArcSliderRow {
                label: "Frequency"
                from: 0; to: 1; stepSize: 0.001          // logarithmic: 20 Hz to 22 kHz
                value: Math.log((eq.band.frequency || 1000) / 20) / Math.log(22000 / 20)
                format: v => Fmt.hz(Math.round(20 * Math.pow(22000 / 20, v)))
                onCommitted: v => eq.setBand(eq.sel, { frequency: Math.round(20 * Math.pow(22000 / 20, v)) })
            }
            ArcSliderRow {
                visible: eq.pass
                last: true
                label: "Slope"
                from: 6; to: 36; stepSize: 6
                value: eq.band.slope || 6
                format: v => v + " dB/oct"
                onCommitted: v => eq.setBand(eq.sel, { slope: Math.round(v) })
            }
            ArcSliderRow {
                visible: !eq.pass
                last: true
                label: "Q"
                from: 0.1; to: 10; stepSize: 0.05
                value: Number(eq.band.q) || 1
                format: v => Number(v).toFixed(2)
                onCommitted: v => eq.setBand(eq.sel, { q: v })
            }
            SettingsSectionLabel { text: "All bands" }
            ArcSliderRow {
                first: true
                label: "Preamp"
                from: -24; to: 24; stepSize: 0.5
                value: Number(page.s.gain_db) || 0
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ gain_db: v })
            }
            SettingRow {
                last: true
                title: "Reset"
                detail: "Every band back to 0 dB."
                trailing: LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: "undo"; text: "Reset"; onClicked: page.set({ gain_db: 0, bands: Fmt.flatBands() }) }
            }
            SettingsSectionLabel { text: "Saved EQs" }
            Repeater {
                id: saved
                model: ArcApi.muse.eqPresets || []
                delegate: SettingRow {
                    id: savedRow
                    required property var modelData
                    required property int index
                    first: index === 0
                    interactive: true
                    selected: (ArcApi.muse.preset || {}).equalizerPreset === modelData.equalizerPresetId
                    iconName: selected ? "check" : "equalizer"
                    title: modelData.name || ""
                    onClicked: ArcApi.call("applyEqPreset", { equalizerPresetId: modelData.equalizerPresetId })
                    trailing: LoomIconButton { iconName: "delete"; tooltipText: "Delete " + savedRow.modelData.name; onClicked: { deleteEq.get().preset = savedRow.modelData; deleteEq.get().open(); } }
                }
            }
            SettingRow {
                first: saved.count === 0
                last: true
                interactive: true
                iconName: "save"
                title: "Save this EQ"
                onClicked: saveEq.get().ask("")
            }
        }
    }
    Lazy {
        id: saveEq
        TextPrompt {
            heading: "Save this EQ"
            label: "Name"
            emptyError: "Enter a name."
            onAccepted: name => ArcApi.call("saveEqPreset", { name: name })
        }
    }
    Lazy {
        id: deleteEq
        ConfirmDialog {
            property var preset: ({})
            heading: "Delete EQ?"
            message: "“" + (preset.name || "") + "” is removed from your account."
            confirmText: "Delete"
            onConfirmed: ArcApi.call("deleteEqPreset", { equalizerPresetId: preset.equalizerPresetId })
        }
    }

    // ---------------------------------------------------------------- Headphone EQ
    Component {
        id: hpeqComp
        Column {
            id: hp
            spacing: 2
            readonly property var line: page.s.equalizer || null
            readonly property var params: line ? ((line.data || {}).parameters || line.parameters || {}) : ({})
            property bool updated: false
            onLineChanged: check()
            Component.onCompleted: check()
            function check() { if (line) ArcApi.request("opra", { op: "check" }, (ok, r) => { if (hp) hp.updated = ok && !!r.updated; }); }
            ArcEqGraph {
                visible: !!hp.line
                width: parent.width
                radius: Style.cornerRadiusL
                editable: false          // OPRA's curve isn't edited here
                bands: Fmt.graphBands(hp.params.bands)
                preGain: Number(hp.params.gain_db) || 0
                range: 12
                opacity: page.s.is_enabled ? 1 : 0.6
            }
            Item { visible: !!hp.line; width: 1; height: Style.spacingM }
            SettingRow {
                first: true
                last: true
                interactive: true
                iconName: "headphones"
                title: hp.line ? (((page.s.vendor || {}).data || {}).name || "") + " " + (((page.s.product || {}).data || {}).name || "") : "Select your headphones"
                detail: hp.updated ? "There's a newer version of this preset. Choose it again to update."
                      : hp.line ? "Preset by " + ((hp.line.data || {}).author || "") + "." : "Search by manufacturer or model."
                onClicked: picker.get().open()
                trailing: [
                    LoomButton { visible: !!hp.line; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Remove"; onClicked: ArcApi.call("clearHeadphoneEq") },
                    DIcon { size: Style.iconSize; name: "chevron_right"; color: Style.onSurfaceVariant }
                ]
            }
        }
    }

    // ---------------------------------------------------------------- Crossfeed
    Component {
        id: crossfeedComp
        Column {
            spacing: 2
            readonly property var levels: ({ low: 4.5, medium: 6, high: 9 })
            ChoiceRow {
                first: true
                title: "Strength"
                options: [{ text: "Low", value: "low" }, { text: "Medium", value: "medium" }, { text: "High", value: "high" }]
                value: Math.round(page.s.frequency) === 700 ? Object.keys(parent.levels).find(k => parent.levels[k] === Number(page.s.feed_level_db)) || "" : ""
                onChosen: v => page.set({ frequency: 700, feed_level_db: parent.levels[v] })
            }
            ArcSliderRow {
                label: "Frequency"
                from: 300; to: 2000; stepSize: 1
                value: Number(page.s.frequency) || 700
                format: v => Math.round(v) + " Hz"
                onCommitted: v => page.set({ frequency: Math.round(v) })
            }
            ArcSliderRow {
                last: true
                label: "Feed level"
                from: 1; to: 15; stepSize: 0.5
                value: Number(page.s.feed_level_db) || 6
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ feed_level_db: v })
            }
        }
    }

    // ---------------------------------------------------------------- Volume leveling
    Component {
        id: levelingComp
        Column {
            spacing: 2
            ChoiceRow { first: true; title: "Mode"; options: Fmt.LEVELING.filter(x => x.value !== "off"); value: page.s.mode || "auto"; onChosen: v => page.set({ mode: v }) }
            ArcSliderRow {
                label: "Target volume level"
                from: -25; to: -14; stepSize: 1
                value: Number(page.s.target_level_db) || -14
                format: v => v + " LUFS"
                onCommitted: v => page.set({ target_level_db: v })
            }
            ArcSliderRow {
                last: true
                label: "Volume adjustment when loudness is unknown"
                from: -15; to: -1; stepSize: 1
                value: Number(page.s.default_gain_db) || -5
                format: v => Fmt.db(v, 0)
                onCommitted: v => page.set({ default_gain_db: v })
            }
        }
    }

    // ---------------------------------------------------------------- Balance
    Component {
        id: balanceComp
        Column {
            id: bal
            spacing: 2
            readonly property var g: page.s.channel_gain_db || [0, 0]
            ArcSliderRow {
                first: true
                label: "Left"
                from: -15; to: 0; stepSize: 0.1
                value: Number(bal.g[0]) || 0
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ channel_gain_db: [v, Number(bal.g[1]) || 0] })
            }
            ArcSliderRow {
                label: "Right"
                from: -15; to: 0; stepSize: 0.1
                value: Number(bal.g[1]) || 0
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ channel_gain_db: [Number(bal.g[0]) || 0, v] })
            }
            ToggleRow { last: true; title: "Mono"; detail: "Both ears get both channels."; checked: !!page.s.mono_mode; onToggled: on => page.set({ mono_mode: on }) }
        }
    }

    // ---------------------------------------------------------------- Sample rate conversion
    Component {
        id: srcComp
        Column {
            spacing: 2
            Choice { first: true; title: "Sample rate conversion"; choices: Fmt.SRC_MODES; value: page.s.mode || "for_compatibility_only"; onChosen: v => page.set({ mode: v }) }
            Choice {
                visible: page.s.mode === "fixed_rate"
                title: "Sample rate"
                choices: [44100, 48000, 88200, 96000, 176400, 192000].map(r => ({ value: r, text: (r / 1000) + " kHz" }))
                value: page.s.sample_rate || 44100
                onChosen: v => page.set({ sample_rate: v })
            }
            Choice { last: true; title: "Filter"; choices: Fmt.SRC_FILTERS; value: page.s.filter || "minimum_phase_precise"; onChosen: v => page.set({ filter: v }) }
        }
    }

    // ---------------------------------------------------------------- DSD
    Component {
        id: dsdComp
        Column {
            spacing: 2
            Choice { first: true; title: "DSD to PCM filter"; choices: Fmt.DSD_FILTERS; value: page.s.dsd_to_pcm_filter || "lowpass_30KHz"; onChosen: v => page.set({ dsd_to_pcm_filter: v }) }
            ArcSliderRow {
                label: "DSD to PCM gain"
                from: 0; to: 6; stepSize: 0.5
                value: Number(page.s.dsd_to_pcm_gain_db === undefined ? 6 : page.s.dsd_to_pcm_gain_db)
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ dsd_to_pcm_gain_db: v })
            }
            Choice { last: true; title: "Sigma-delta modulator"; choices: Fmt.MODULATORS; value: page.s.modulator || "5th_order_clans"; onChosen: v => page.set({ modulator: v }) }
        }
    }

    // ---------------------------------------------------------------- Headroom management
    Component {
        id: headroomComp
        Column {
            spacing: 2
            ChoiceRow { first: true; last: page.s.mode !== "manual"; title: "Headroom management"; options: Fmt.HEADROOM; value: page.s.mode || "auto"; onChosen: v => page.set({ mode: v }) }
            ArcSliderRow {
                visible: page.s.mode === "manual"
                last: true
                label: "Headroom adjustment"
                from: -30; to: 0; stepSize: 0.5
                value: Number(page.s.manual_gain_db) || -3
                format: v => Fmt.db(v)
                onCommitted: v => page.set({ manual_gain_db: v })
            }
        }
    }

    Lazy { id: picker; ArcOpraPicker {} }
}
