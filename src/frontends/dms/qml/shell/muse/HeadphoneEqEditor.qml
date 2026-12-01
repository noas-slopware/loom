import QtQuick
import Loom

// Roon's headphone EQ (the Open Headphone DB): vendors -> products -> presets, a search by model
// name, the selected preset, "Export to Parametric EQ" and the custom repo. `dspHeadphoneLoad`
// goes out when the editor opens; the lists are the dspHeadphoneDb prop.
Column {
    id: root
    property var item
    readonly property var db: Roon.dspHeadphoneDb || ({})
    readonly property var sel: item && item.selected ? item.selected : null
    readonly property bool inProducts: !!db.products
    spacing: Ui.spacingM
    Component.onCompleted: if (item) Roon.muse("dspHeadphoneLoad", { oid: item.subOid })
    function browse(extra) { Roon.muse("dspHeadphoneBrowse", Object.assign({ oid: item.subOid }, extra || {})); }

    // The preset in use.
    ListRow {
        id: presetRow
        width: root.width
        // Compact windows put Export under the text.
        height: Ui.compact ? presetText.implicitHeight + exportBtn.height + Ui.spacingM * 2 + Ui.spacingS : 88
        interactive: false
        first: true
        last: true
        restColor: Theme.surfaceContainerLow
        Column {
            id: presetText
            x: 0
            width: Ui.compact ? parent.width : parent.width - exportBtn.width - Ui.spacingL
            y: Ui.compact ? Ui.spacingM : (parent.height - height) / 2
            StyledText { width: parent.width; text: root.sel ? ((root.sel.vendor || "") + " " + (root.sel.product || "")).trim() : "No headphones selected"; font.pixelSize: Ui.fontSizeLarge }
            StyledText { width: parent.width; visible: !!(root.sel && root.sel.author); text: "Preset created by " + (root.sel ? root.sel.author : ""); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            StyledText { width: parent.width; text: "Distributed by OPRA from Roon"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            Row {
                visible: !!(root.item && root.item.hasUpdate)
                spacing: Ui.spacingS
                StyledText { text: "There's an updated version of this preset."; font.pixelSize: Ui.fontSizeSmall; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
                DButton { variant: "text"; text: "Update"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: root.sel.oid }) }
            }
        }
        DButton {
            id: exportBtn
            x: Ui.compact ? 0 : parent.width - width
            y: Ui.compact ? presetText.y + presetText.height + Ui.spacingS : (parent.height - height) / 2
            variant: "tonal"
            iconName: "ios_share"
            text: "Export to Parametric EQ"
            buttonHeight: Ui.buttonHeightXS
            enabled: !!root.sel
            onClicked: exportPrompt.ask(root.sel ? ((root.sel.vendor || "") + " " + (root.sel.product || "")).trim() : "")
        }
    }
    StyledText {
        visible: !!root.item && !!root.item.loadStatus && root.item.loadStatus !== "Success"
        width: parent.width
        text: root.item ? root.item.loadStatus || "" : ""
        color: Theme.onSurfaceVariant
    }

    // Search + back.
    Row {
        width: parent.width
        spacing: Ui.spacingS
        DIconButton {
            visible: root.inProducts
            icon: "arrow_back"
            tooltip: "Back"
            anchors.verticalCenter: parent.verticalCenter
            onClicked: { search.text = ""; root.browse(); }
        }
        DTextField {
            id: search
            width: parent.width - (root.inProducts ? 40 + Ui.spacingS : 0)
            placeholder: "Search by model name"
            onEdited: delay.restart()
            onAccepted: { delay.stop(); root.browse({ query: text }); }
            Timer { id: delay; interval: 350; onTriggered: root.browse({ query: search.text }) }
        }
    }
    StyledText {
        visible: !root.inProducts && !!root.item && root.item.vendorCount > 0 && (root.db.vendors || []).length > 0
        text: (root.item ? root.item.vendorCount : 0) + " vendors"
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeSmall
    }

    // Vendors.
    Column {
        visible: !root.inProducts
        width: parent.width
        spacing: 2
        Repeater {
            model: root.db.vendors || []
            delegate: ListRow {
                required property var modelData
                required property int index
                width: root.width
                height: 48
                first: index === 0
                last: index === (root.db.vendors || []).length - 1
                restColor: Theme.surfaceContainerLow
                onClicked: root.browse({ vendor: modelData.oid })
                StyledText { anchors.left: parent.left; anchors.right: cnt.left; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                StyledText { id: cnt; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData.count; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
        }
    }
    // Products with their presets.
    Column {
        visible: root.inProducts
        width: parent.width
        spacing: Ui.spacingM
        StyledText {
            visible: (root.db.products || []).length === 0
            width: parent.width
            text: "No presets found for this headphone model"
            color: Theme.onSurfaceVariant
        }
        Repeater {
            model: root.db.products || []
            delegate: Column {
                id: prod
                required property var modelData
                width: root.width
                spacing: 2
                StyledText { width: parent.width; text: (prod.modelData.vendor ? prod.modelData.vendor + " " : "") + prod.modelData.name; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                StyledText { visible: (prod.modelData.presets || []).length === 0; width: parent.width; text: "No presets found for this headphone model"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                Repeater {
                    model: prod.modelData.presets || []
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: prod.width
                        height: 64
                        first: index === 0
                        last: index === (prod.modelData.presets || []).length - 1
                        selected: !!root.sel && root.sel.oid === modelData.oid
                        onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: modelData.oid })
                        Column {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: "Preset created by " + (modelData.author || ""); }
                            StyledText { width: parent.width; text: [modelData.type, modelData.details].filter(x => !!x).join(" · "); visible: text !== ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                    }
                }
            }
        }
    }
    Row {
        spacing: Ui.spacingS
        DButton { variant: "text"; text: "Use custom repo"; buttonHeight: Ui.buttonHeightXS; onClicked: repoPrompt.ask(root.item ? root.item.customUrl || "" : "") }
        DButton { visible: !!(root.item && root.item.customUrl); variant: "text"; text: "Clear Custom Repo"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: "" }) }
    }
    TextPrompt {
        id: exportPrompt
        heading: "Save parametric EQ preset"
        label: "EQ name"
        emptyError: "Enter a name for your preset"
        onAccepted: text => Roon.muse("dspHeadphoneExport", { oid: root.item.subOid, name: text })
    }
    TextPrompt {
        id: repoPrompt
        heading: "Use custom repo"
        label: "REPO URL"
        confirmText: "Save"
        emptyError: "Enter a repo URL"
        onAccepted: text => Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: text })
    }
}
