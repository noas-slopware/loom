import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "ArcFmt.js" as Fmt

// ARC's MUSE: the profile's presets, the output it plays to with its settings, then a row per block with its switch. Everything
// runs in arcd on this device; presets sync with the account.
FormCard.FormCardPage {
    id: page
    title: "MUSE"
    property var navArgs: ({})
    function reload() {}
    function shotDevice() { deviceDialog.show(); }
    function shotNew() { page.newPreset(); }

    readonly property var muse: ArcApi.muse
    readonly property var s: muse.settings || ({})
    readonly property var out: muse.output || ({})
    readonly property var used: (ArcApi.outputs.rows || []).find(r => r.id === ArcApi.outputs.id) || ({})
    function newPreset() { nameDialog.ask("New preset", "Create", "list-add", "", name => ArcApi.call("newDspPreset", { name: name })); }

    actions: [
        Kirigami.Action { icon.name: "document-edit"; text: "Edit presets"; onTriggered: Router.window.showPage("musepresets") },
        Kirigami.Action { icon.name: "view-refresh"; text: "Sync presets"; displayHint: Kirigami.DisplayHint.AlwaysHide; onTriggered: ArcApi.call("museSync") }
    ]

    component Block: FormCard.FormButtonDelegate {
        id: row
        property string block
        property string key            // the block's name in the settings; "" for one without a switch
        readonly property bool on: key !== "" && !!(page.s[key] || {}).is_enabled
        text: Fmt.BLOCK_TITLES[block]
        description: Fmt.blockText(block, page.s)
        trailingLogo.visible: key === ""
        onClicked: Router.window.openPage("musedetail", "", { block: block })
        Component {
            id: switchComp
            Controls.Switch {
                checked: row.on
                Accessible.name: row.text
                onToggled: {
                    ArcApi.setMuse(row.key, { is_enabled: checked });
                    checked = Qt.binding(() => row.on);
                }
            }
        }
        // FormButtonDelegate.trailing (Kirigami Addons 1.8+), else the end of its content row.
        Component.onCompleted: {
            if (key === "")
                return;
            if ("trailing" in row)
                row.trailing = switchComp.createObject(row);
            else
                switchComp.createObject(row.contentItem);
        }
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        visible: !!page.used.bitPerfect
        type: Kirigami.MessageType.Information
        text: "Bit-perfect is on for " + (page.out.name || "this output") + ", so MUSE is skipped there."
    }

    FormCard.FormHeader { title: "Presets" }
    FormCard.FormCard {
        FormCard.AbstractFormDelegate {
            background: null
            focusPolicy: Qt.NoFocus
            contentItem: Flow {
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.muse.presets || []
                    delegate: Controls.Button {
                        required property var modelData
                        text: modelData.name || ""
                        icon.name: Fmt.presetIcon(modelData.icon)
                        checkable: true
                        checked: modelData.dspPresetId === page.muse.presetId
                        onClicked: {
                            ArcApi.call("selectDspPreset", { dspPresetId: modelData.dspPresetId });
                            checked = Qt.binding(() => modelData.dspPresetId === page.muse.presetId);
                        }
                    }
                }
                Controls.Button { flat: true; text: "New preset"; icon.name: "list-add"; onClicked: page.newPreset() }
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: Fmt.presetIcon(page.out.icon)
            text: page.out.name || "No output"
            description: "Playing here. Device settings."
            onClicked: deviceDialog.show()
        }
    }

    FormCard.FormHeader { title: "Sound" }
    FormCard.FormCard {
        Block {
            block: "eq"; key: "parametric_eq"; icon.name: "view-media-equalizer"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "hpeq"; key: "headphone_eq"; icon.name: "audio-headphones-symbolic"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "crossfeed"; key: "crossfeed"; icon.name: "audio-volume-high"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "leveling"; key: "volume_leveling"; icon.name: "player-volume"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "balance"; key: "balance"; icon.name: "distribute-horizontal-center"
        }
    }
    FormCard.FormHeader { title: "Conversion" }
    FormCard.FormCard {
        Block {
            block: "src"; icon.name: "transform-scale"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "dsd"; icon.name: "audio-x-generic"
        }
        FormCard.FormDelegateSeparator {}
        Block {
            block: "headroom"; icon.name: "office-chart-line"
        }
    }

    ArcNameDialog { id: nameDialog }

    // The output's own settings: its highest rate and how DSD reaches it. Built when it opens.
    Loader {
        id: deviceDialog
        active: false
        function show() { active = true; item.open(); }
        sourceComponent: SheetDialog {
            title: "Device settings"
            formContent: true
            preferredWidth: Kirigami.Units.gridUnit * 24
            standardButtons: Kirigami.Dialog.Close
            ColumnLayout {
                id: form
                spacing: 0
                readonly property var dev: page.muse.device || ({})
                readonly property var rates: [44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000]
                // arcd sends DSD as PCM or over PCM (DoP); ARC's two other strategies need hardware support it doesn't have.
                readonly property var dsd: Fmt.DSD_STRATEGY.filter(x => x.value === "convert_to_pcm" || (x.value === "dop" && page.used.kind === "alsa"))
                FormCard.FormComboBoxDelegate {
                    text: "Max PCM sample rate"
                    model: form.rates.map(r => (r / 1000) + " kHz")
                    currentIndex: form.rates.indexOf(form.dev.max_pcm_sample_rate || 192000)
                    onActivated: index => ArcApi.call("setDeviceSettings", { max_pcm_sample_rate: form.rates[index] })
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormComboBoxDelegate {
                    text: "DSD playback strategy"
                    description: page.used.kind === "alsa" ? "" : "DSD over PCM needs a sound card picked under Outputs."
                    model: form.dsd.map(x => x.text)
                    currentIndex: Math.max(0, form.dsd.findIndex(x => x.value === form.dev.dsd_playback_strategy))
                    onActivated: index => ArcApi.call("setDeviceSettings", { dsd_playback_strategy: form.dsd[index].value })
                }
            }
        }
    }
}
