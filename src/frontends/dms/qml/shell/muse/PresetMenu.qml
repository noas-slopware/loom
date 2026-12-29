import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's preset menus (menu_dsp_engine, menu_parametric_equalizer): optional rows on top (Save, Revert), one row per
// preset (tap loads it, the ⋮ edits it), and the footer row ("Save preset as...", "Save EQ as...").
LoomMenu {
    id: root
    property var presets: []          // [{oid, name}]
    property string activeOid: ""
    property var topItems: []         // [{text, action}]
    property string footerText: "Save preset as..."
    property string emptyText: "You don't have any presets"
    signal topTriggered(string action)
    signal load(string oid)
    signal edit(string oid, string name)
    signal saveAs

    Repeater {
        model: root.topItems
        delegate: DMenuItem {
            required property var modelData
            text: modelData.text
            onClicked: { root.close(); root.topTriggered(modelData.action); }
        }
    }
    DMenuDivider {}
    LineText {
        visible: root.presets.length === 0
        width: parent.width
        leftPadding: Style.spacingM
        rightPadding: Style.spacingM
        topPadding: Style.spacingS
        bottomPadding: Style.spacingS
        text: root.emptyText
        color: Style.onSurfaceVariant
    }
    Repeater {
        model: root.presets
        delegate: DMenuItem {
            id: preset
            required property var modelData
            text: modelData.name
            iconName: modelData.oid === root.activeOid ? "check" : " "
            trailingIconName: " "   // keeps the label clear of the ⋮
            Accessible.checked: modelData.oid === root.activeOid
            onClicked: { root.close(); root.load(modelData.oid); }
            LoomIconButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                buttonSize: Style.buttonHeightXS
                iconName: "more_vert"
                tooltipText: "Edit"
                onClicked: { root.close(); root.edit(preset.modelData.oid, preset.modelData.name); }
            }
        }
    }
    DMenuDivider { visible: root.presets.length > 0 }
    DMenuItem {
        text: root.footerText
        iconName: root.presets.length > 0 ? "add" : ""
        onClicked: { root.close(); root.saveAs(); }
    }
}
