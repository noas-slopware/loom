import QtQuick
import qs.DCommon.Widgets
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Settings

// ARC's MUSE: the profile's presets, the output it plays to with its settings, then a row per block with its switch. Everything
// runs in arcd on this device; presets sync with the account.
ArcPage {
    id: page
    title: "MUSE"
    function shotDevice() { deviceDialog.show(); }
    function shotNew() { newPreset.get().ask(""); }
    readonly property var muse: ArcApi.muse
    readonly property var s: muse.settings || ({})
    readonly property var out: muse.output || ({})
    readonly property var used: (ArcApi.outputs.rows || []).find(r => r.id === ArcApi.outputs.id) || ({})

    actions: [
        LoomIconButton { variant: "tonal"; iconName: "sync"; tooltipText: "Sync presets"; onClicked: ArcApi.call("museSync") },
        LoomButton { variant: "tonal"; iconName: "edit"; text: "Edit presets"; onClicked: Window.window.navigate("musepresets", {}) }
    ]

    component Block: SettingRow {
        id: row
        property string block
        readonly property bool switchable: Fmt.switchable(block)
        interactive: true
        title: Fmt.BLOCK_TITLES[block]
        detail: Fmt.blockText(block, page.s)
        onClicked: Window.window.navigate("musedetail", { block: block })
        trailing: [
            DToggle { visible: row.switchable; checked: !!(page.s[Fmt.BLOCK_KEYS[row.block]] || {}).is_enabled; onToggled: on => ArcApi.setMuse(Fmt.BLOCK_KEYS[row.block], { is_enabled: on }) },
            DIcon { size: Style.iconSize; visible: !row.switchable; name: "chevron_right"; color: Style.onSurfaceVariant }
        ]
    }

    Flow {
        width: parent.width
        spacing: Style.spacingS
        bottomPadding: Style.spacingM
        Repeater {
            model: page.muse.presets || []
            delegate: LoomChip {
                required property var modelData
                iconName: Fmt.presetSymbol(modelData.icon)
                text: modelData.name || ""
                selected: modelData.dspPresetId === page.muse.presetId
                onClicked: ArcApi.call("selectDspPreset", { dspPresetId: modelData.dspPresetId })
            }
        }
        LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; iconName: "add"; text: "New preset"; onClicked: newPreset.get().ask("") }
    }
    SettingRow {
        first: true
        last: true
        interactive: true
        iconName: Fmt.presetSymbol(page.out.icon)
        title: page.out.name || "No output"
        detail: "Playing here. Device settings."
        onClicked: deviceDialog.show()
        trailing: DIcon { size: Style.iconSize; name: "tune"; color: Style.onSurfaceVariant }
    }

    SettingsSectionLabel { text: "Sound" }
    Block { first: true; block: "eq"; iconName: "equalizer" }
    Block { block: "hpeq"; iconName: "headphones" }
    Block { block: "crossfeed"; iconName: "hearing" }
    Block { block: "leveling"; iconName: "volume_down" }
    Block { last: true; block: "balance"; iconName: "balance" }
    SettingsSectionLabel { text: "Conversion" }
    Block { first: true; block: "src"; iconName: "transform" }
    Block { block: "dsd"; iconName: "graphic_eq" }
    Block { last: true; block: "headroom"; iconName: "vertical_align_top" }

    Lazy {
        id: newPreset
        TextPrompt {
            heading: "New preset"
            label: "Name"
            confirmText: "Create"
            emptyError: "Enter a name."
            onAccepted: name => ArcApi.call("newDspPreset", { name: name })
        }
    }
    // The output's own settings: its highest rate and how DSD reaches it. Built when it opens.
    Loader {
        id: deviceDialog
        active: false
        function show() { active = true; item.open(); }
        sourceComponent: LoomDialog {
            id: dlg
            heading: "Device settings"
            dialogWidth: 520
            readonly property var dev: page.muse.device || ({})
            // arcd sends DSD as PCM or over PCM (DoP); ARC's two other strategies need hardware support it doesn't have.
            readonly property var dsd: Fmt.DSD_STRATEGY.filter(x => x.value === "convert_to_pcm" || (x.value === "dop" && page.used.kind === "alsa"))
            Column {
                width: parent.width
                spacing: 2
                SettingRow {
                    first: true
                    title: "Max PCM sample rate"
                    trailing: ChoiceField {
                        fieldWidth: 140
                        options: [44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000].map(r => ({ value: r, label: (r / 1000) + " kHz" }))
                        value: dlg.dev.max_pcm_sample_rate || 192000
                        onChoose: v => ArcApi.call("setDeviceSettings", { max_pcm_sample_rate: v })
                    }
                }
                SettingRow {
                    last: true
                    title: "DSD playback strategy"
                    detail: page.used.kind === "alsa" ? "" : "DSD over PCM needs a sound card picked under Outputs."
                    trailing: ChoiceField {
                        options: Fmt.options(dlg.dsd)
                        value: dlg.dsd.some(x => x.value === dlg.dev.dsd_playback_strategy) ? dlg.dev.dsd_playback_strategy : "convert_to_pcm"
                        onChoose: v => ArcApi.call("setDeviceSettings", { dsd_playback_strategy: v })
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: dlg.close() } ]
        }
    }
}
