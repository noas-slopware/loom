import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// The editor of the chosen MUSE filter (Roon's right-hand side): its name, switch and description,
// then what the kind needs: the generic `controls` renderer for every kind, plus the special
// editors for parametric EQ, procedural EQ, speaker setup, sample rate conversion rules,
// convolution and headphone EQ. A kind we don't know shows its name and switch only.
ColumnLayout {
    id: root
    property string itemOid: ""
    property var dlg: null
    property bool showTitle: true         // false where the page header already says it (phone)
    readonly property var dsp: Roon.zoneDsp || ({})
    readonly property var item: (dsp.items || []).find(i => i.oid === itemOid) || null
    readonly property string kind: item ? item.kind : ""
    readonly property var known: ["headroom", "src", "crossfeed", "speakerSetup", "convolution", "radiance", "audezePresets", "audezeSpatializer",
                                  "parametricEq", "peq", "headphoneEq"]
    spacing: Kirigami.Units.largeSpacing

    Kirigami.PlaceholderMessage {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit * 2
        visible: !root.item
        icon.name: "view-media-equalizer"
        text: "Choose a filter"
        explanation: "Pick one from the list to change its settings."
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: !!root.item
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 2
                text: root.item ? root.item.title : ""
                wrapMode: Text.Wrap
                visible: root.showTitle
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !root.showTitle
                text: "On"
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Switch {
                visible: !!root.item && !!root.item.canToggle
                checked: !!(root.item && root.item.enabled)
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: checked ? "Turn this filter off" : "Turn this filter on"
                onToggled: Roon.muse("setDspItemEnabled", { oid: root.itemOid, on: checked })
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.item && !!root.item.description
            text: root.item && root.item.description ? root.item.description : ""
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }

        // generic controls (skipped for kinds that draw their own, except their extra switches)
        FormCard.FormCard {
            maximumWidth: Kirigami.Units.gridUnit * 80
            Layout.fillWidth: true
            visible: !!root.item && (root.item.controls || []).length > 0 && root.kind !== "peq"
            MuseControls { Layout.fillWidth: true; controls: root.item ? root.item.controls : [] }
        }

        SrcRulesEditor { Layout.fillWidth: true; visible: root.kind === "src" && (item.rules || []).length > 0; item: root.item || ({}) }
        SpeakerEditor { Layout.fillWidth: true; visible: root.kind === "speakerSetup"; item: root.item || ({}) }
        ConvolutionEditor { Layout.fillWidth: true; visible: root.kind === "convolution"; item: root.item || ({}) }

        Loader {
            Layout.fillWidth: true
            active: root.kind === "parametricEq"
            visible: active
            sourceComponent: ParametricEqEditor {
                spec: root.item ? root.item.spec : ({ bands: [] })
                specOid: root.item ? root.item.subOid : ""
                eqPresets: root.dsp.config ? root.dsp.config.eqPresets || [] : []
                dlg: root.dlg
            }
        }
        Loader {
            Layout.fillWidth: true
            active: root.kind === "peq"
            visible: active
            sourceComponent: PeqEditor {
                item: root.item || ({})
                dlg: root.dlg
                eqPresets: root.dsp.config ? root.dsp.config.eqPresets || [] : []
            }
        }
        Loader {
            Layout.fillWidth: true
            active: root.kind === "headphoneEq"
            visible: active
            sourceComponent: HeadphoneEqEditor { item: root.item || ({}); dlg: root.dlg }
        }
    }
}
