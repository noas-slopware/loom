import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's Headphone EQ (Open Headphone DB): loads the database when the editor opens; the selected
// preset on top ("Selected", product, vendor, author, details, "Clear", the update line, "Export to
// Parametric EQ"); then the browser: "All manufacturers" > vendor, a search box, vendor cards with
// their logos, products with their line art and "<n> preset(s)", and each product's presets with
// "Select". Roon.dspHeadphoneDb is { vendors [{oid, name, count, image}] } or
// { products [{oid, name, vendor, type, count, image, presets [{oid, author, type, details}]}] }.
ColumnLayout {
    id: root
    property var item: ({})
    property var dlg: null
    readonly property var db: Roon.dspHeadphoneDb || ({})
    readonly property var vendors: db.vendors || []
    readonly property var products: db.products || []
    readonly property var sel: item.selected || null
    readonly property var upd: item.updatedPreset || null
    property string vendorName: ""
    property string vendorOid: ""
    readonly property string query: search.text.trim()
    spacing: Kirigami.Units.largeSpacing

    Component.onCompleted: if (item.subOid) Roon.muse("dspHeadphoneLoad", { oid: item.subOid })

    function browse(vendor) {
        const a = { oid: item.subOid };
        if (vendor) a.vendor = vendor;
        if (query !== "") a.query = query;
        Roon.muse("dspHeadphoneBrowse", a);
    }
    function allManufacturers() { search.text = ""; vendorName = ""; vendorOid = ""; Roon.muse("dspHeadphoneBrowse", { oid: item.subOid }); }
    function exportPreset() {
        dlg.askPreset({ title: "Save parametric EQ preset", label: "Name", emptyError: "",
                        text: sel ? [sel.author, sel.product].filter(s => !!s).join(" - ") : "",
                        presets: Roon.zoneDsp && Roon.zoneDsp.config ? Roon.zoneDsp.config.eqPresets || [] : [],
                        onSave: name => Roon.muse("dspHeadphoneExport", { oid: item.subOid, name: name }) });
    }

    // load errors: Roon's sentence with the reason
    RowLayout {
        Layout.fillWidth: true
        visible: !!root.item.loadErrorText
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Icon { source: "dialog-error"; color: Kirigami.Theme.negativeTextColor; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
        Controls.Label { Layout.fillWidth: true; text: root.item.loadErrorText || ""; wrapMode: Text.Wrap; color: Kirigami.Theme.negativeTextColor }
    }

    // the selected preset
    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        visible: !!root.sel
        FormCard.AbstractFormDelegate {
            Layout.fillWidth: true
            hoverEnabled: false
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { text: "Selected"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.fillWidth: true; text: root.sel ? root.sel.product || "" : ""; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                Controls.Label { Layout.fillWidth: true; visible: !!root.sel && !!root.sel.vendor; text: root.sel ? root.sel.vendor || "" : ""; wrapMode: Text.Wrap }
                Controls.Label { Layout.fillWidth: true; visible: !!root.sel && !!root.sel.author; text: root.sel ? root.sel.author || "" : ""; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !!root.sel && !!root.sel.details
                    text: root.sel ? root.sel.details || "" : ""
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.disabledTextColor
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: !!root.upd
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon { source: "dialog-information"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
                    Controls.Label { Layout.fillWidth: true; text: "There's an updated version of this preset"; wrapMode: Text.Wrap }
                    Controls.Button {
                        text: "Update"
                        onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: root.upd.oid })
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Button {
                        text: "Export to Parametric EQ"
                        icon.name: "document-export"
                        onClicked: root.exportPreset()
                    }
                    Controls.Button {
                        text: "Clear"
                        icon.name: "edit-clear"
                        onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: null })
                    }
                }
            }
        }
    }

    FormCard.FormCard {
        maximumWidth: Kirigami.Units.gridUnit * 80
        Layout.fillWidth: true
        FormCard.FormTextDelegate {
            visible: !root.sel
            text: "No headphone selected"
            description: root.item.vendorCount ? root.item.vendorCount + " vendors available." : ""
        }
        FormCard.FormDelegateSeparator { visible: !root.sel }
        FormCard.FormButtonDelegate {
            text: root.item.customUrl ? "Custom repo: " + root.item.customUrl : "Use custom repo"
            icon.name: "folder-remote"
            onClicked: root.dlg.askName("Use custom repo", "REPO URL", root.item.customUrl || "", "Use",
                                        url => Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: url }),
                                        root.item.customUrl ? "Clear Custom Repo" : "",
                                        () => Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: "" }))
        }
        FormCard.FormDelegateSeparator {}
        // settings_dsp.ohd_see_here and dsp_headphone_eq_attribution (the copyright link).
        FormCard.AbstractFormDelegate {
            hoverEnabled: false
            background: null
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    linkColor: Kirigami.Theme.linkColor
                    text: "OPRA is an open, community-maintained directory of product information and EQ compensation curves that optimize a wide range of headphone models. For more information or to contribute <a href=\"https://go.roonlabs.com/Roon/OPRA\">see here</a>."
                    onLinkActivated: link => Qt.openUrlExternally(link)
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    linkColor: Kirigami.Theme.linkColor
                    color: Kirigami.Theme.disabledTextColor
                    text: "Distributed by <a href=\"https://go.roonlabs.com/Roon/OPRA_attribution\">OPRA from Roon</a>"
                    onLinkActivated: link => Qt.openUrlExternally(link)
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
        }
    }

    // breadcrumb: All manufacturers > vendor
    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.ToolButton {
            text: "All manufacturers"
            enabled: root.vendorName !== "" || root.products.length > 0
            onClicked: root.allManufacturers()
        }
        Kirigami.Icon { visible: root.vendorName !== ""; source: "arrow-right"; Layout.preferredWidth: Kirigami.Units.iconSizes.small; Layout.preferredHeight: Layout.preferredWidth }
        Controls.Label { visible: root.vendorName !== ""; text: root.vendorName; font.weight: Font.DemiBold }
        Item { Layout.fillWidth: true }
    }

    // search
    Kirigami.SearchField {
        id: search
        Layout.fillWidth: true
        placeholderText: root.vendorName !== "" ? "Search by model name" : "Search by model name or manufacturer"
        inputMethodHints: Qt.ImhNoPredictiveText
        delaySearch: true
        onAccepted: root.browse(root.vendorOid)
    }

    Controls.Frame {
        Layout.fillWidth: true
        Layout.preferredHeight: Kirigami.Units.gridUnit * 22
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
                        width: ld.width
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            CoverImage {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: ld.modelData.image || ""
                                requestSize: 120
                                fallbackIcon: "audio-headphones"
                            }
                            Controls.Label { Layout.fillWidth: true; text: ld.modelData.name || ""; elide: Text.ElideRight }
                            Controls.Label { text: ld.modelData.count; color: Kirigami.Theme.disabledTextColor }
                        }
                        onClicked: { root.vendorName = ld.modelData.name; root.vendorOid = ld.modelData.oid; search.text = ""; Roon.muse("dspHeadphoneBrowse", { oid: root.item.subOid, vendor: ld.modelData.oid }); }
                    }
                }
                Component {
                    id: productComp
                    ColumnLayout {
                        width: ld.width
                        spacing: 0
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: Kirigami.Units.largeSpacing
                            spacing: Kirigami.Units.largeSpacing
                            CoverImage {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: ld.modelData.image || ""
                                requestSize: 120
                                fallbackIcon: "audio-headphones"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: (ld.modelData.vendor ? ld.modelData.vendor + " " : "") + ld.modelData.name
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }
                                Controls.Label {
                                    readonly property int n: ld.modelData.count !== undefined ? ld.modelData.count : (ld.modelData.presets || []).length
                                    text: n + (n === 1 ? " preset" : " presets")
                                    font: Ui.smallFont
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }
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
                                id: pr
                                required property var modelData
                                readonly property bool current: !!root.sel && root.sel.oid === modelData.oid
                                Layout.fillWidth: true
                                highlighted: current
                                onClicked: Roon.muse("dspHeadphoneSetPreset", { oid: root.item.subOid, preset: pr.modelData.oid })
                                contentItem: RowLayout {
                                    spacing: Kirigami.Units.largeSpacing
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Controls.Label { Layout.fillWidth: true; text: pr.modelData.author || "Preset"; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            visible: !!pr.modelData.details
                                            text: pr.modelData.details || ""
                                            wrapMode: Text.Wrap
                                            font: Ui.smallFont
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                    }
                                    Controls.Label { text: pr.current ? "Selected" : "Select"; color: pr.current ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.linkColor }
                                }
                            }
                        }
                        Kirigami.Separator { Layout.fillWidth: true }
                    }
                }
            }
        }
        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 2
            visible: list.count === 0
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: root.query !== "" ? "No matches for \"" + root.query + "\"."
                    : root.item.loadStatus === "IsLoading" || !root.item.loadStatus ? "Loading the headphone database…" : ""
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.Button {
                Layout.alignment: Qt.AlignHCenter
                visible: root.query !== ""
                text: "Reset"
                onClicked: { search.text = ""; root.browse(root.vendorOid); }
            }
        }
    }
}
