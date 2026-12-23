import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "ArcFmt.js" as Fmt

// One MUSE block of ARC's (navArgs.block: eq, hpeq, crossfeed, leveling, balance, src, dsd, headroom): what it does, its switch
// and its controls. Every change applies to what plays at once.
FormCard.FormCardPage {
    id: detail   // not "page": FormComboBoxDelegate has a property of that name, which wins inside the Components below
    property var navArgs: ({})
    function reload() {}
    function shotPick() { picker.open(); }
    readonly property string block: (navArgs && navArgs.block) || "eq"
    readonly property string key: Fmt.BLOCK_KEYS[block]
    readonly property var s: (ArcApi.muse.settings || {})[key] || ({})
    readonly property bool switchable: Fmt.switchable(block)
    title: Fmt.BLOCK_TITLES[block] || "MUSE"
    function set(values) { ArcApi.setMuse(key, values); }

    component Choice: FormCard.FormComboBoxDelegate {
        id: choice
        property var choices: []
        property string value
        signal chosen(string v)
        model: choices.map(c => c.text)
        currentIndex: choices.findIndex(c => c.value === choice.value)
        onActivated: index => choice.chosen(choice.choices[index].value)
    }
    // A few named settings side by side.
    component Steps: FormCard.AbstractFormDelegate {
        id: steps
        property var choices: []      // [{text, on, apply()}]
        background: null
        focusPolicy: Qt.NoFocus
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: steps.choices.length
                delegate: Controls.Button {
                    required property int index
                    readonly property var c: steps.choices[index] || ({})
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    checkable: true
                    checked: !!c.on
                    text: c.text || ""
                    Accessible.name: c.name || text
                    onClicked: { c.apply(); checked = Qt.binding(() => !!c.on); }
                }
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        visible: detail.switchable
        FormCard.FormSwitchDelegate {
            text: detail.title
            checked: !!detail.s.is_enabled
            onToggled: { detail.set({ is_enabled: checked }); checked = Qt.binding(() => !!detail.s.is_enabled); }
        }
    }
    FormCard.FormSectionText {
        visible: text !== ""
        text: Fmt.BLOCK_HELP[detail.block] || ""
    }

    Loader {
        Layout.fillWidth: true
        sourceComponent: ({ eq: eqComp, hpeq: hpeqComp, crossfeed: crossfeedComp, leveling: levelingComp, balance: balanceComp, src: srcComp, dsd: dsdComp, headroom: headroomComp })[detail.block]
    }

    // ---------------------------------------------------------------- Equalizer
    Component {
        id: eqComp
        ColumnLayout {
            id: eq
            spacing: 0
            property int sel: 0
            property var preview: null       // while a dot is dragged
            readonly property var bands: detail.s.bands || []
            readonly property var band: bands[sel] || ({})
            readonly property bool pass: ["low_pass", "high_pass"].indexOf(band.type) >= 0
            readonly property bool gains: ["low_pass", "high_pass", "band_pass", "band_stop"].indexOf(band.type) < 0
            function setBand(i, values) { detail.set({ bands: bands.map((x, k) => k === i ? Object.assign({}, x, values) : x) }); }

            FormCard.FormCard {
                Layout.topMargin: Kirigami.Units.largeSpacing
                FormCard.AbstractFormDelegate {
                    background: null
                    focusPolicy: Qt.NoFocus
                    contentItem: EqGraph {
                        bands: Fmt.graphBands(eq.preview || eq.bands)
                        preGain: Number(detail.s.gain_db) || 0
                        range: 24
                        selected: eq.sel
                        opacity: detail.s.is_enabled ? 1 : 0.6
                        onBandSelected: index => eq.sel = index
                        onBandDragged: (index, frequency, gain) => {
                            eq.preview = eq.bands.map((x, k) => k === index ? Object.assign({}, x, eq.gains ? { frequency: Math.round(frequency), gain_db: gain } : { frequency: Math.round(frequency) }) : x);
                        }
                        onBandReleased: {
                            if (eq.preview)
                                detail.set({ bands: eq.preview });
                            eq.preview = null;
                        }
                    }
                }
                Steps {
                    choices: eq.bands.map((b, i) => ({ text: String(i + 1), name: "Band " + (i + 1), on: eq.sel === i, apply: () => eq.sel = i }))
                }
            }
            FormCard.FormHeader { title: "Band " + (eq.sel + 1) }
            FormCard.FormCard {
                visible: eq.bands.length > 0
                FormCard.FormSwitchDelegate {
                    text: "On"
                    checked: eq.band.is_enabled !== false
                    onToggled: { eq.setBand(eq.sel, { is_enabled: checked }); checked = Qt.binding(() => eq.band.is_enabled !== false); }
                }
                FormCard.FormDelegateSeparator {}
                Choice {
                    text: "Filter type"
                    choices: Fmt.BAND_TYPES
                    value: eq.band.type || "peak_dip"
                    onChosen: v => eq.setBand(eq.sel, { type: v })
                }
                FormCard.FormDelegateSeparator {}
                ArcSlider {
                    visible: eq.gains
                    label: "Gain"
                    from: -24; to: 24; stepSize: 0.5
                    value: Number(eq.band.gain_db) || 0
                    format: v => Fmt.db(v)
                    onCommitted: v => eq.setBand(eq.sel, { gain_db: v })
                }
                FormCard.FormDelegateSeparator { visible: eq.gains }
                ArcSlider {
                    label: "Frequency"
                    from: 0; to: 1; stepSize: 0.001          // logarithmic: 20 Hz to 22 kHz
                    value: Math.log((eq.band.frequency || 1000) / 20) / Math.log(22000 / 20)
                    format: v => Fmt.hz(Math.round(20 * Math.pow(22000 / 20, v)))
                    onCommitted: v => eq.setBand(eq.sel, { frequency: Math.round(20 * Math.pow(22000 / 20, v)) })
                }
                FormCard.FormDelegateSeparator {}
                ArcSlider {
                    visible: eq.pass
                    label: "Slope"
                    from: 6; to: 36; stepSize: 6
                    value: eq.band.slope || 6
                    format: v => v + " dB/oct"
                    onCommitted: v => eq.setBand(eq.sel, { slope: Math.round(v) })
                }
                ArcSlider {
                    visible: !eq.pass
                    label: "Q"
                    from: 0.1; to: 10; stepSize: 0.05
                    value: Number(eq.band.q) || 1
                    format: v => Number(v).toFixed(2)
                    onCommitted: v => eq.setBand(eq.sel, { q: v })
                }
            }
            FormCard.FormHeader { title: "All bands" }
            FormCard.FormCard {
                ArcSlider {
                    label: "Preamp"
                    from: -24; to: 24; stepSize: 0.5
                    value: Number(detail.s.gain_db) || 0
                    format: v => Fmt.db(v)
                    onCommitted: v => detail.set({ gain_db: v })
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Reset"
                    icon.name: "edit-undo"
                    onClicked: detail.set({ gain_db: 0, bands: Fmt.flatBands() })
                }
            }
            FormCard.FormHeader { title: "Saved EQs" }
            FormCard.FormCard {
                Repeater {
                    model: ArcApi.muse.eqPresets || []
                    delegate: ColumnLayout {
                        id: saved
                        required property var modelData
                        required property int index
                        readonly property bool current: (ArcApi.muse.preset || {}).equalizerPreset === modelData.equalizerPresetId
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: saved.index > 0 }
                        FormCard.FormButtonDelegate {
                            id: savedRow
                            text: saved.modelData.name || ""
                            icon.name: saved.current ? "checkmark" : "view-media-equalizer"
                            trailingLogo.visible: false
                            onClicked: ArcApi.call("applyEqPreset", { equalizerPresetId: saved.modelData.equalizerPresetId })
                            Component {
                                id: deleteButton
                                Controls.ToolButton {
                                    icon.name: "edit-delete"
                                    display: Controls.AbstractButton.IconOnly
                                    text: "Delete " + saved.modelData.name
                                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                    Controls.ToolTip.text: text
                                    onClicked: { deleteEq.preset = saved.modelData; deleteEq.open(); }
                                }
                            }
                            Component.onCompleted: {
                                if ("trailing" in savedRow)
                                    savedRow.trailing = deleteButton.createObject(savedRow);
                                else
                                    deleteButton.createObject(savedRow.contentItem);
                            }
                        }
                    }
                }
                FormCard.FormDelegateSeparator { visible: (ArcApi.muse.eqPresets || []).length > 0 }
                FormCard.FormButtonDelegate {
                    text: "Save this EQ"
                    icon.name: "document-save"
                    onClicked: nameDialog.ask("Save this EQ", "Save", "document-save", "", name => ArcApi.call("saveEqPreset", { name: name }))
                }
            }
        }
    }
    Kirigami.PromptDialog {
        id: deleteEq
        property var preset: ({})
        title: "Delete EQ?"
        subtitle: "“" + (preset.name || "") + "” is removed from your account."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Delete"; icon.name: "edit-delete"; onTriggered: { deleteEq.close(); ArcApi.call("deleteEqPreset", { equalizerPresetId: deleteEq.preset.equalizerPresetId }); } }
        ]
    }

    // ---------------------------------------------------------------- Headphone EQ
    Component {
        id: hpeqComp
        ColumnLayout {
            id: hp
            spacing: 0
            readonly property var line: detail.s.equalizer || null
            readonly property var params: line ? ((line.data || {}).parameters || line.parameters || {}) : ({})
            property bool updated: false
            onLineChanged: check()
            Component.onCompleted: check()
            function check() { if (line) ArcApi.request("opra", { op: "check" }, (ok, r) => { if (hp) hp.updated = ok && !!r.updated; }); }
            FormCard.FormCard {
                FormCard.AbstractFormDelegate {
                    visible: !!hp.line
                    background: null
                    focusPolicy: Qt.NoFocus
                    contentItem: EqGraph {
                        enabled: false       // OPRA's curve isn't edited here
                        bands: Fmt.graphBands(hp.params.bands)
                        preGain: Number(hp.params.gain_db) || 0
                        opacity: detail.s.is_enabled ? 1 : 0.6
                    }
                }
                FormCard.FormDelegateSeparator { visible: !!hp.line }
                FormCard.FormButtonDelegate {
                    icon.name: "audio-headphones-symbolic"
                    text: hp.line ? (((detail.s.vendor || {}).data || {}).name || "") + " " + (((detail.s.product || {}).data || {}).name || "") : "Select your headphones"
                    description: hp.updated ? "There's a newer version of this preset. Choose it again to update."
                               : hp.line ? "Preset by " + ((hp.line.data || {}).author || "") + "." : "Search by manufacturer or model."
                    onClicked: picker.open()
                }
                FormCard.FormDelegateSeparator { visible: !!hp.line }
                FormCard.FormButtonDelegate {
                    visible: !!hp.line
                    text: "Remove headphone preset"
                    icon.name: "edit-delete-remove"
                    trailingLogo.visible: false
                    onClicked: ArcApi.call("clearHeadphoneEq")
                }
            }
        }
    }

    // ---------------------------------------------------------------- Crossfeed
    Component {
        id: crossfeedComp
        FormCard.FormCard {
            Steps {
                choices: [["Low", 700, 4.5], ["Medium", 700, 6.0], ["High", 700, 9.0]].map(x => ({ text: x[0],
                    on: Math.round(detail.s.frequency) === x[1] && Number(detail.s.feed_level_db) === x[2], apply: () => detail.set({ frequency: x[1], feed_level_db: x[2] }) }))
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "Frequency"
                from: 300; to: 2000; stepSize: 1
                value: Number(detail.s.frequency) || 700
                format: v => Math.round(v) + " Hz"
                onCommitted: v => detail.set({ frequency: Math.round(v) })
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "Feed level"
                from: 1; to: 15; stepSize: 0.5
                value: Number(detail.s.feed_level_db) || 6
                format: v => Fmt.db(v)
                onCommitted: v => detail.set({ feed_level_db: v })
            }
        }
    }

    // ---------------------------------------------------------------- Volume leveling
    Component {
        id: levelingComp
        FormCard.FormCard {
            Steps {
                choices: Fmt.LEVELING.filter(x => x.value !== "off").map(x => ({ text: x.text, on: (detail.s.mode || "auto") === x.value, apply: () => detail.set({ mode: x.value }) }))
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "Target volume level"
                from: -25; to: -14; stepSize: 1
                value: Number(detail.s.target_level_db) || -14
                format: v => v + " LUFS"
                onCommitted: v => detail.set({ target_level_db: v })
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "Volume adjustment when loudness is unknown"
                from: -15; to: -1; stepSize: 1
                value: Number(detail.s.default_gain_db) || -5
                format: v => Fmt.db(v, 0)
                onCommitted: v => detail.set({ default_gain_db: v })
            }
        }
    }

    // ---------------------------------------------------------------- Balance
    Component {
        id: balanceComp
        FormCard.FormCard {
            id: bal
            readonly property var g: detail.s.channel_gain_db || [0, 0]
            ArcSlider {
                label: "Left"
                from: -15; to: 0; stepSize: 0.1
                value: Number(bal.g[0]) || 0
                format: v => Fmt.db(v)
                onCommitted: v => detail.set({ channel_gain_db: [v, Number(bal.g[1]) || 0] })
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "Right"
                from: -15; to: 0; stepSize: 0.1
                value: Number(bal.g[1]) || 0
                format: v => Fmt.db(v)
                onCommitted: v => detail.set({ channel_gain_db: [Number(bal.g[0]) || 0, v] })
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                text: "Mono"
                description: "Both ears get both channels."
                checked: !!detail.s.mono_mode
                onToggled: { detail.set({ mono_mode: checked }); checked = Qt.binding(() => !!detail.s.mono_mode); }
            }
        }
    }

    // ---------------------------------------------------------------- Sample rate conversion
    Component {
        id: srcComp
        FormCard.FormCard {
            Choice {
                text: "Sample rate conversion"
                choices: Fmt.SRC_MODES
                value: detail.s.mode || "for_compatibility_only"
                onChosen: v => detail.set({ mode: v })
            }
            FormCard.FormDelegateSeparator { visible: detail.s.mode === "fixed_rate" }
            Choice {
                visible: detail.s.mode === "fixed_rate"
                text: "Sample rate"
                choices: [44100, 48000, 88200, 96000, 176400, 192000].map(r => ({ value: String(r), text: (r / 1000) + " kHz" }))
                value: String(detail.s.sample_rate || 44100)
                onChosen: v => detail.set({ sample_rate: parseInt(v, 10) })
            }
            FormCard.FormDelegateSeparator {}
            Choice {
                text: "Filter"
                choices: Fmt.SRC_FILTERS
                value: detail.s.filter || "minimum_phase_precise"
                onChosen: v => detail.set({ filter: v })
            }
        }
    }

    // ---------------------------------------------------------------- DSD
    Component {
        id: dsdComp
        FormCard.FormCard {
            Choice {
                text: "DSD to PCM filter"
                choices: Fmt.DSD_FILTERS
                value: detail.s.dsd_to_pcm_filter || "lowpass_30KHz"
                onChosen: v => detail.set({ dsd_to_pcm_filter: v })
            }
            FormCard.FormDelegateSeparator {}
            ArcSlider {
                label: "DSD to PCM gain"
                from: 0; to: 6; stepSize: 0.5
                value: Number(detail.s.dsd_to_pcm_gain_db === undefined ? 6 : detail.s.dsd_to_pcm_gain_db)
                format: v => Fmt.db(v)
                onCommitted: v => detail.set({ dsd_to_pcm_gain_db: v })
            }
            FormCard.FormDelegateSeparator {}
            Choice {
                text: "Sigma-delta modulator"
                choices: Fmt.MODULATORS
                value: detail.s.modulator || "5th_order_clans"
                onChosen: v => detail.set({ modulator: v })
            }
        }
    }

    // ---------------------------------------------------------------- Headroom management
    Component {
        id: headroomComp
        FormCard.FormCard {
            Choice {
                text: "Headroom management"
                choices: Fmt.HEADROOM
                value: detail.s.mode || "auto"
                onChosen: v => detail.set({ mode: v })
            }
            FormCard.FormDelegateSeparator { visible: detail.s.mode === "manual" }
            ArcSlider {
                visible: detail.s.mode === "manual"
                label: "Headroom adjustment"
                from: -30; to: 0; stepSize: 0.5
                value: Number(detail.s.manual_gain_db) || -3
                format: v => Fmt.db(v)
                onCommitted: v => detail.set({ manual_gain_db: v })
            }
        }
    }

    ArcNameDialog { id: nameDialog }
    ArcOpraPicker { id: picker }
}
