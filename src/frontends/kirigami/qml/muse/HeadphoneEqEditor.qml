import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's Headphone EQ (Open Headphone DB): loads the database when the editor opens, a search box
// (dspHeadphoneBrowse {query}), the vendor list, then the vendor's products and their presets;
// choosing a preset is dspHeadphoneSetPreset. The selected preset shows with "Export to Parametric
// EQ" (dspHeadphoneExport). Roon.dspHeadphoneDb is { vendors [{oid, name, count}] } or
// { products [{oid, name, vendor, type, presets [{oid, author, type, details}]}] }.
ColumnLayout {
    id: root
    property var item: ({})
    property var dlg: null
    readonly property var db: Roon.dspHeadphoneDb || ({})
    readonly property var vendors: db.vendors || []
    readonly property var products: db.products || []
    readonly property var sel: item.selected || null
    property string vendorName: ""
    spacing: Kirigami.Units.largeSpacing

    Component.onCompleted: if (item.subOid) Roon.muse("dspHeadphoneLoad", { oid: item.subOid })

    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        FormCard.FormTextDelegate {
            visible: !!root.sel
            text: root.sel ? (root.sel.vendor + " " + root.sel.product).trim() : ""
            description: root.sel && root.sel.author ? "Preset created by " + root.sel.author : ""
        }
        FormCard.FormDelegateSeparator { visible: !!root.sel }
        FormCard.FormTextDelegate {
            visible: !root.sel
            text: "No headphone selected"
            description: root.item.loadStatus && root.item.loadStatus !== "Success" ? "Database: " + root.item.loadStatus : (root.item.vendorCount ? root.item.vendorCount + " vendors available." : "")
        }
        FormCard.FormButtonDelegate {
            visible: !!root.sel && !!root.item.hasUpdate
            text: "There's an updated version of this preset. Update"
            icon.name: "view-refresh"
            onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: root.sel.oid })
        }
        FormCard.FormDelegateSeparator { visible: !!root.sel && !!root.item.hasUpdate }
        FormCard.FormButtonDelegate {
            visible: !!root.sel
            text: "Export to Parametric EQ"
            icon.name: "document-export"
            onClicked: root.dlg.askName("Save parametric EQ preset", "Preset name", root.sel ? (root.sel.vendor + " " + root.sel.product).trim() : "", "Save",
                                        name => Roon.muse("dspHeadphoneExport", { oid: root.item.subOid, name: name }))
        }
        FormCard.FormDelegateSeparator { visible: !!root.sel }
        FormCard.FormButtonDelegate {
            text: root.item.customUrl ? "Custom repo: " + root.item.customUrl : "Use custom repo"
            icon.name: "folder-remote"
            onClicked: root.dlg.askName("Use custom repo", "REPO URL", root.item.customUrl || "", "Use",
                                        url => Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: url }),
                                        root.item.customUrl ? "Clear Custom Repo" : "",
                                        () => Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: "" }))
        }
        FormCard.FormTextDelegate { text: "Distributed by OPRA from Roon" }
    }

    // search
    Controls.TextField {
        id: search
        Layout.fillWidth: true
        placeholderText: "Search by model name"
        inputMethodHints: Qt.ImhNoPredictiveText
        onTextEdited: searchTimer.restart()
        onAccepted: { searchTimer.stop(); root.runSearch(); }
        Timer { id: searchTimer; interval: 350; onTriggered: root.runSearch() }
    }
    function runSearch() {
        root.vendorName = "";
        Roon.muse("dspHeadphoneBrowse", search.text.trim() === "" ? { oid: item.subOid } : { oid: item.subOid, query: search.text.trim() });
    }

    // back from a vendor or search result to the vendors
    Controls.Button {
        visible: root.products.length > 0 || root.vendorName !== ""
        text: "All vendors"
        icon.name: "go-previous"
        onClicked: { search.text = ""; root.vendorName = ""; Roon.muse("dspHeadphoneBrowse", { oid: root.item.subOid }); }
    }

    Controls.Frame {
        Layout.fillWidth: true
        Layout.preferredHeight: Kirigami.Units.gridUnit * 20
        padding: 0
        ListView {
            id: list
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            model: root.products.length > 0 ? root.products : root.vendors
            delegate: Loader {
                id: ld
                required property var modelData
                width: ListView.view.width
                sourceComponent: root.products.length > 0 ? productComp : vendorComp
                Component {
                    id: vendorComp
                    Controls.ItemDelegate {
                        text: ld.modelData.name || ""
                        icon.name: "folder"
                        width: ld.width
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Kirigami.Icon { Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth; source: "folder" }
                            Controls.Label { Layout.fillWidth: true; text: ld.modelData.name || ""; elide: Text.ElideRight }
                            Controls.Label { text: ld.modelData.count; color: Kirigami.Theme.disabledTextColor }
                        }
                        onClicked: { root.vendorName = ld.modelData.name; Roon.muse("dspHeadphoneBrowse", { oid: root.item.subOid, vendor: ld.modelData.oid }); }
                    }
                }
                Component {
                    id: productComp
                    ColumnLayout {
                        width: ld.width
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            Layout.margins: Kirigami.Units.largeSpacing
                            text: (ld.modelData.vendor ? ld.modelData.vendor + " " : "") + ld.modelData.name
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            Layout.leftMargin: Kirigami.Units.largeSpacing
                            Layout.bottomMargin: Kirigami.Units.largeSpacing
                            visible: (ld.modelData.presets || []).length === 0
                            text: "No presets found for this headphone model"
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Repeater {
                            model: ld.modelData.presets || []
                            delegate: Controls.ItemDelegate {
                                required property var modelData
                                readonly property bool current: !!root.sel && root.sel.oid === modelData.oid
                                Layout.fillWidth: true
                                highlighted: current
                                text: (modelData.author || "Preset") + (modelData.details ? " · " + modelData.details : "")
                                icon.name: current ? "checkmark" : "audio-headphones"
                                onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: modelData.oid })
                            }
                        }
                        Kirigami.Separator { Layout.fillWidth: true }
                    }
                }
            }
        }
        Controls.Label {
            anchors.centerIn: parent
            visible: list.count === 0
            text: root.item.loadStatus && root.item.loadStatus !== "Success" ? "Loading the headphone database…" : "Nothing found."
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
