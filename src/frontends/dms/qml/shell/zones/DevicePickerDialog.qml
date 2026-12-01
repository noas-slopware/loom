import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's "Find your device" (dialog_device_picker). In Device setup it identifies the device (or the
// bridged one) inside the open setup transaction; in Settings > Audio's enable flow ("Enable this
// device") the pick enables the device as that product. Data: zoneSetup.vendors (zoneSetupVendors)
// and zoneSetup.products (zoneSetupProducts: the auto-detected matches with `device`, a vendor's
// products with `vendor`, a search with `filter`).
DDialog {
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

    StyledText {
        width: parent.width
        text: root.enableFlow ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                              : "By selecting your device Roon can use the proper artwork and audio settings for your setup."
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    DTextField { id: filterField; width: parent.width; placeholder: "Search by model name or manufacturer"; onEdited: filterTimer.restart() }
    Column {
        visible: root.deviceName !== ""
        width: parent.width
        StyledText { text: "Device name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        StyledText { width: parent.width; text: root.deviceName }
    }
    Row {
        visible: !root.enableFlow && !!root.currentProduct.name
        width: parent.width
        spacing: Ui.spacingM
        Column {
            width: parent.width - clearLink.width - Ui.spacingM
            StyledText { text: "Current device"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width; text: root.currentProduct.name || "" }
        }
        LinkText { id: clearLink; text: "Clear"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter; onActivated: root.choose(null) }
    }

    // A vendor's page: back arrow, its products.
    Row {
        visible: !!root.vendor
        spacing: Ui.spacingS
        DIconButton { icon: "arrow_back"; tooltip: "Back"; onClicked: { root.vendor = null; root.reload(); } }
        StyledText { text: root.vendor ? root.vendor.name : ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
    }
    StyledText {
        visible: !root.vendor
        text: root.filter !== "" ? "Filtered on \"" + root.filter + "\"" : "Possible matches"
        color: Theme.primary
        font.weight: Ui.fontWeightMedium
    }
    Column {
        visible: root.products.length === 0 && root.filter !== ""
        width: parent.width
        spacing: Ui.spacingS
        StyledText { width: parent.width; text: "No devices found that match \"" + root.filter + "\""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DButton { variant: "text"; text: "Reset filter"; onClicked: { filterField.text = ""; root.vendor = null; root.reload(); } }
    }
    Flow {
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.products
            delegate: Rectangle {
                required property var modelData
                readonly property bool current: root.currentProduct.oid === modelData.oid
                width: Ui.compact ? parent.width : (parent.width - Ui.spacingS) / 2
                height: 64
                radius: Theme.radius("l")
                color: current ? Theme.secondaryContainer : Theme.surfaceContainerHighest
                StateLayer { hovered: pm.containsMouse; pressed: pm.pressed }
                Row {
                    anchors.fill: parent
                    anchors.margins: Ui.spacingM
                    spacing: Ui.spacingM
                    CoverArt { width: 40; height: 40; imageKey: modelData.lineArt || ""; placeholderIcon: "speaker"; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        width: parent.width - 40 - Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: modelData.name || modelData.model || "" }
                        StyledText { width: parent.width; text: (modelData.vendor || "") + (modelData.roonReady ? " · Roon Ready" : modelData.roonTested ? " · Roon Tested" : ""); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    }
                }
                MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.choose(modelData.oid) }
            }
        }
        // The enable flow's "My device isn't here": enable it as it is.
        Rectangle {
            visible: root.enableFlow && !root.vendor
            width: Ui.compact ? parent.width : (parent.width - Ui.spacingS) / 2
            height: 64
            radius: Theme.radius("l")
            color: Theme.surfaceContainerHighest
            StateLayer { hovered: nm.containsMouse; pressed: nm.pressed }
            StyledText { anchors.centerIn: parent; text: "My device isn't here"; color: Theme.primary; font.weight: Ui.fontWeightMedium }
            MouseArea { id: nm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.choose(null) }
        }
    }
    StyledText { visible: !root.vendor && root.vendors.length > 0; text: "All manufacturers"; color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
    Flow {
        visible: !root.vendor
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.vendors
            delegate: Rectangle {
                required property var modelData
                width: 112
                height: 72
                radius: Theme.radius("l")
                color: Theme.surfaceContainerHighest
                StateLayer { hovered: vm.containsMouse; pressed: vm.pressed }
                Column {
                    anchors.centerIn: parent
                    width: parent.width - Ui.spacingS * 2
                    spacing: 2
                    CoverArt { visible: !!modelData.image; width: 72; height: 32; imageKey: modelData.image || ""; anchors.horizontalCenter: parent.horizontalCenter; radius: 0 }
                    StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.name; font.pixelSize: Ui.fontSizeSmall }
                }
                MouseArea {
                    id: vm
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { root.vendor = modelData; Roon.muse("zoneSetupProducts", { vendor: modelData.oid, bridged: root.bridged }); }
                }
            }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
}
