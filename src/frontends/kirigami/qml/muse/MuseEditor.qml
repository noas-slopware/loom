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

    // Screenshot hooks: call fn on the open editor (the EQ menu, the band type picker, the convolution errors).
    function shot(fn) {
        for (const ed of [eqLoader.item, convEd])
            if (ed && ed.visible !== false && typeof ed[fn] === "function") { ed[fn](); return; }
    }

    // Roon shows its MUSE intro on this side when nothing is chosen, and for a filter with no panel
    // (Sonarworks, a kind it doesn't know); Audeze's spatializer has a panel with nothing on it.
    MuseIntro {
        Layout.fillWidth: true
        Layout.topMargin: root.item ? 0 : Kirigami.Units.gridUnit
        visible: !root.item
    }
    // Paragraphs split by a blank line; the words in descriptionLinks become links.
    function richDescription(it) {
        if (!it || !it.description) return "";
        let s = String(it.description).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        for (const l of (it.descriptionLinks || []))
            s = s.replace(l.text, "<a href=\"" + l.url + "\">" + l.text + "</a>");
        return s.split(/\n\s*\n/).join("<br><br>").replace(/\n/g, "<br>");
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
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: checked ? "Turn this filter off" : "Turn this filter on"
                onToggled: Roon.muse("setDspItemEnabled", { oid: root.itemOid, on: checked })
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.item && !!root.item.description
            text: root.richDescription(root.item)
            textFormat: Text.StyledText
            linkColor: Kirigami.Theme.linkColor
            onLinkActivated: link => Qt.openUrlExternally(link)
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        MuseIntro {
            Layout.fillWidth: true
            visible: !!root.item && root.known.indexOf(root.kind) < 0
        }

        // generic controls (skipped for kinds that draw their own, except their extra switches)
        MuseControls {
            Layout.fillWidth: true
            visible: !!root.item && (root.item.controls || []).length > 0 && root.kind !== "peq" && root.kind !== "audezePresets"
            controls: root.item ? root.item.controls : []
        }
        AudezePresetsEditor { Layout.fillWidth: true; visible: root.kind === "audezePresets"; item: root.item || ({}) }

        SrcRulesEditor { Layout.fillWidth: true; visible: root.kind === "src" && (item.rules || []).length > 0; item: root.item || ({}) }
        SpeakerEditor { Layout.fillWidth: true; visible: root.kind === "speakerSetup"; item: root.item || ({}) }
        ConvolutionEditor { id: convEd; Layout.fillWidth: true; visible: root.kind === "convolution"; item: root.item || ({}) }

        Loader {
            id: eqLoader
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
