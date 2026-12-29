import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's "Find your device" (dialog_device_picker). In Device setup it identifies the device (or the
// bridged one) inside the open setup transaction; in Settings > Audio's enable flow ("Enable this
// device") the pick enables the device as that product. Data: zoneSetup.vendors (zoneSetupVendors)
// and zoneSetup.products (zoneSetupProducts: the auto-detected matches with `device`, a vendor's
// products with `vendor`, a search with `filter`).
LoomDialog {
    id: root
    property bool bridged: false
    property bool enableFlow: false
    property string deviceOid: ""
    property string deviceName: ""
    property var currentProduct: ({})
    property var vendor: null          // a vendor's page while one is open
    readonly property string filter: filterField.text.trim()
    readonly property var vendors: Roon.zoneSetup.vendors || []
    readonly property var products: Roon.zoneSetup.products || []
    signal picked(var productOid)
    heading: enableFlow ? "Enable this device" : "Find your device"
    dialogWidth: 520

    function begin(opts) {
        bridged = !!opts.bridged;
        enableFlow = !!opts.enableFlow;
        deviceOid = opts.device || "";
        deviceName = opts.deviceName || "";
        currentProduct = opts.product || ({});
        vendor = null;
        filterField.text = "";
        reload();
        open();
    }
    function reload() {
        const a = { bridged: bridged };
        if (deviceOid) a.device = deviceOid;
        if (filter !== "") a.filter = filter;
        Roon.muse("zoneSetupVendors", a);
        if (vendor) Roon.muse("zoneSetupProducts", { vendor: vendor.oid, bridged: bridged });
        else Roon.muse("zoneSetupProducts", a);
    }
    function choose(oid) {
        if (enableFlow) Roon.muse("enableAudioDeviceAs", { oid: deviceOid, product: oid });
        else Roon.muse(bridged ? "zoneSetupIdentifyBridged" : "zoneSetupIdentify", { product: oid });
        picked(oid);
        close();
    }
    Timer { id: filterTimer; interval: 300; onTriggered: { root.vendor = null; root.reload(); } }

    LineText {
        width: parent.width
        text: root.enableFlow ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                              : "By selecting your device Roon can use the proper artwork and audio settings for your setup."
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    DSearchField { id: filterField; width: parent.width; placeholderText: "Search by model name or manufacturer"; onTextEdited: filterTimer.restart() }
    Column {
        visible: root.deviceName !== ""
        width: parent.width
        LineText { text: "Device name"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        LineText { width: parent.width; text: root.deviceName }
    }
    Row {
        visible: !root.enableFlow && !!root.currentProduct.name
        width: parent.width
        spacing: Style.spacingM
        Column {
            width: parent.width - clearLink.width - Style.spacingM
            LineText { text: "Current device"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: parent.width; text: root.currentProduct.name || "" }
        }
        LinkText { id: clearLink; text: "Clear"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter; onActivated: root.choose(null) }
    }

    // A vendor's page: back arrow, its products.
    Row {
        visible: !!root.vendor
        spacing: Style.spacingS
        LoomIconButton { iconName: "arrow_back"; tooltipText: "Back"; onClicked: { root.vendor = null; root.reload(); } }
        LineText { text: root.vendor ? root.vendor.name : ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
    }
    LineText {
        visible: !root.vendor
        text: root.filter !== "" ? "Filtered on \"" + root.filter + "\"" : "Possible matches"
        color: Style.primary
        font.weight: Style.fontWeightMedium
    }
    Column {
        visible: root.products.length === 0 && root.filter !== ""
        width: parent.width
        spacing: Style.spacingS
        EmptyState { compact: true; width: parent.width; icon: "search_off"; text: "No devices found that match \"" + root.filter + "\"" }
        LoomButton { variant: "text"; text: "Reset filter"; onClicked: { filterField.text = ""; root.vendor = null; root.reload(); } }
    }
    Flow {
        width: parent.width
        spacing: Style.spacingS
        Repeater {
            model: root.products
            delegate: Rectangle {
                required property var modelData
                readonly property bool current: root.currentProduct.oid === modelData.oid
                width: Ui.compact ? parent.width : (parent.width - Style.spacingS) / 2
                height: 64
                radius: Style.cornerRadiusL
                color: current ? Style.secondaryContainer : Style.chipSurfaceNested
                Row {
                    anchors.fill: parent
                    anchors.margins: Style.spacingM
                    spacing: Style.spacingM
                    CoverArt { width: 40; height: 40; imageKey: modelData.lineArt || ""; placeholderIcon: "speaker"; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        width: parent.width - 40 - Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: modelData.name || modelData.model || "" }
                        LineText { width: parent.width; text: (modelData.vendor || "") + (modelData.roonReady ? " · Roon Ready" : modelData.roonTested ? " · Roon Tested" : ""); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    }
                }
                StateLayer { id: pm; anchors.fill: parent; onClicked: root.choose(modelData.oid) }
            }
        }
        // The enable flow's "My device isn't here": enable it as it is.
        Rectangle {
            visible: root.enableFlow && !root.vendor
            width: Ui.compact ? parent.width : (parent.width - Style.spacingS) / 2
            height: 64
            radius: Style.cornerRadiusL
            color: Style.chipSurfaceNested
            LineText { anchors.centerIn: parent; text: "My device isn't here"; color: Style.primary; font.weight: Style.fontWeightMedium }
            StateLayer { id: nm; anchors.fill: parent; onClicked: root.choose(null) }
        }
    }
    LineText { visible: !root.vendor && root.vendors.length > 0; text: "All manufacturers"; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
    Flow {
        visible: !root.vendor
        width: parent.width
        spacing: Style.spacingS
        Repeater {
            model: root.vendors
            delegate: Rectangle {
                required property var modelData
                width: 112
                height: 72
                radius: Style.cornerRadiusL
                color: Style.chipSurfaceNested
                Column {
                    anchors.centerIn: parent
                    width: parent.width - Style.spacingS * 2
                    spacing: 2
                    CoverArt { visible: !!modelData.image; width: 72; height: 32; imageKey: modelData.image || ""; anchors.horizontalCenter: parent.horizontalCenter; radius: 0 }
                    LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.name; font.pixelSize: Style.fontSizeSmall }
                }
                StateLayer {
                    id: vm
                    anchors.fill: parent
                    onClicked: { root.vendor = modelData; Roon.muse("zoneSetupProducts", { vendor: modelData.oid, bridged: root.bridged }); }
                }
            }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
}
