import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's Audeze presets: the models grouped under Roon's series headers ("Flagship Series", ...), each
// with its description and "More info" (go.roonlabs.com/Roon/dsppreset-<key>); tapping one selects it
// (dspSet on the preset control). The rest (Roon's "Customize" expander: Mix, Filter) is the generic
// renderer. The model pictures are Roon's own client assets and are not drawn here.
ColumnLayout {
    id: root
    property var item: ({})
    readonly property var presetCtl: (item.controls || []).find(c => c.type === "choice" && (c.options || []).some(o => o.series !== undefined)) || null
    readonly property var series: {
        const out = [];
        for (const o of (presetCtl ? presetCtl.options : [])) {
            const s = o.series || "";
            if (out.length === 0 || out[out.length - 1].name !== s) out.push({ name: s, models: [] });
            out[out.length - 1].models.push(o);
        }
        return out;
    }
    spacing: Kirigami.Units.largeSpacing

    Repeater {
        model: root.series
        delegate: ColumnLayout {
            id: grp
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            FormCard.FormHeader { Layout.fillWidth: true; maximumWidth: Kirigami.Units.gridUnit * 80; visible: grp.modelData.name !== ""; title: grp.modelData.name }
            FormCard.FormCard {
                maximumWidth: Kirigami.Units.gridUnit * 80
                Layout.fillWidth: true
                Repeater {
                    model: grp.modelData.models
                    delegate: ColumnLayout {
                        id: m
                        required property var modelData
                        required property int index
                        readonly property bool current: !!root.presetCtl && root.presetCtl.value === modelData.value
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: m.index > 0 }
                        FormCard.AbstractFormDelegate {
                            Layout.fillWidth: true
                            highlighted: m.current
                            onClicked: Roon.muse("dspSet", { oid: root.presetCtl.oid, prop: root.presetCtl.prop, value: m.modelData.value })
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Kirigami.Icon {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                    Layout.preferredHeight: Layout.preferredWidth
                                    source: m.current ? "checkmark" : "audio-headphones"
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label { Layout.fillWidth: true; text: m.modelData.label || m.modelData.value; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        visible: !!m.modelData.description
                                        text: m.modelData.description || ""
                                        wrapMode: Text.Wrap
                                        font: Ui.smallFont
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                }
                                Controls.Button {
                                    visible: !!m.modelData.moreInfoUrl
                                    text: "More info"
                                    flat: true
                                    onClicked: Qt.openUrlExternally(m.modelData.moreInfoUrl)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    MuseControls {
        Layout.fillWidth: true
        controls: root.item.controls || []
        skipProp: root.presetCtl ? root.presetCtl.prop : ""
    }
}
