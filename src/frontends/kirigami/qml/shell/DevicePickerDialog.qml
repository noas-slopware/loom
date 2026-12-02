import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's product picker (dialog_device_picker): "Find your device", or "Enable this device" in the enable flow of a
// device Roon could only guess (productState candidate_match). The auto-detected "Possible matches", the "All
// manufacturers" grid (zoneSetup.vendors) and a vendor's products all land in zoneSetup.products; a filter searches
// both. Picking a product emits picked(oid); "Clear" and "My device isn't here" emit picked(null).
SheetDialog {
    id: root
    property bool enableFlow: false
    property bool bridged: false
    property string deviceOid
    property string deviceName
    property var current: ({})
    property var vendor: null          // {oid, name} while a vendor's page is open
    property string filter: ""
    signal picked(var product)

    readonly property var zs: Roon.zoneSetup || ({})
    readonly property var vendors: zs.vendors || []
    readonly property var products: zs.products || []

    // opts: {device, deviceName, current, bridged, enableFlow}
    function openFor(opts) {
        deviceOid = String(opts.device || "");
        deviceName = opts.deviceName || "";
        current = opts.current || ({});
        bridged = !!opts.bridged;
        enableFlow = !!opts.enableFlow;
        vendor = null;
        filter = "";
        search.text = "";
        reload();
        open();
    }
    function base() {
        const a = {};
        if (deviceOid) a.device = deviceOid;
        if (bridged) a.bridged = true;
        return a;
    }
    function reload() {
        const v = base();
        if (filter) v.filter = filter;
        Roon.muse("zoneSetupVendors", v);
        const p = base();
        if (filter) p.filter = filter;
        if (vendor) p.vendor = vendor.oid;
        Roon.muse("zoneSetupProducts", p);
    }
    function choose(oid) { picked(oid); close(); }

    title: enableFlow ? "Enable this device" : "Find your device"
    preferredWidth: Kirigami.Units.gridUnit * 34
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    Timer { id: typing; interval: 350; onTriggered: { root.filter = search.text.trim(); root.reload(); } }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.enableFlow
                ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                : "By selecting your device Roon can use the proper artwork and audio settings for your setup."
        }
        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            placeholderText: "Search by model name or manufacturer"
            onTextEdited: typing.restart()
            onAccepted: { typing.stop(); root.filter = text.trim(); root.reload(); }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.deviceName !== ""
            Controls.Label { text: "Device name"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.fillWidth: true; text: root.deviceName; elide: Text.ElideRight; font.weight: Font.DemiBold }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !root.enableFlow && !!root.current && !!root.current.oid
            Controls.Label { text: "Current device"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.fillWidth: true; text: root.current ? (root.current.name || "") : ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
            Controls.Button { flat: true; text: "Clear"; icon.name: "edit-clear"; onClicked: root.choose(null) }
        }

        // A vendor's page: back arrow, its name, and the filter it is narrowed by.
        RowLayout {
            Layout.fillWidth: true
            visible: root.vendor !== null
            Controls.ToolButton {
                icon.name: "go-previous"
                text: "Back"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: { root.vendor = null; root.reload(); }
            }
            Kirigami.Heading { level: 4; text: root.vendor ? root.vendor.name : ""; Layout.fillWidth: true; elide: Text.ElideRight }
        }
        Controls.Label {
            visible: root.filter !== ""
            text: "Filtered on \"" + root.filter + "\""
            color: Kirigami.Theme.disabledTextColor
        }

        Kirigami.Heading {
            visible: root.vendor === null && root.filter === "" && root.products.length > 0
            level: 4
            text: "Possible matches"
        }
        // Products: line art, name, vendor.
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.products
                delegate: Tile {
                    required property var modelData
                    image: modelData.lineArt || ""
                    fallbackIcon: "audio-card"
                    text: modelData.name || modelData.model || ""
                    subtitle: modelData.vendor || ""
                    checked: !!root.current && root.current.oid === modelData.oid
                    onClicked: root.choose(modelData.oid)
                }
            }
            Tile {
                visible: root.enableFlow
                fallbackIcon: "dialog-question"
                text: "My device isn't here"
                onClicked: root.choose(null)
            }
        }
        ColumnLayout {
            visible: root.filter !== "" && root.products.length === 0 && root.vendors.length === 0
            Layout.fillWidth: true
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "No devices found that match \"" + root.filter + "\"" }
            Controls.Button { text: "Reset filter"; icon.name: "edit-clear"; onClicked: { search.text = ""; root.filter = ""; root.reload(); } }
        }

        Kirigami.Heading {
            visible: root.vendor === null && root.vendors.length > 0
            level: 4
            text: "All manufacturers"
        }
        Flow {
            visible: root.vendor === null
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.vendors
                delegate: Tile {
                    required property var modelData
                    image: modelData.image || ""
                    fallbackIcon: "audio-speakers"
                    text: modelData.name || ""
                    onClicked: { root.vendor = { oid: modelData.oid, name: modelData.name }; root.reload(); }
                }
            }
        }
    }

    // A picker tile: art (or an icon), a name and an optional second line.
    component Tile: Controls.ItemDelegate {
        id: tile
        property string image
        property string fallbackIcon
        property string subtitle
        width: Kirigami.Units.gridUnit * 8
        height: Kirigami.Units.gridUnit * 8
        highlighted: checked
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Image {
                    id: img
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectFit
                    source: tile.image ? Roon.artUrl(tile.image, 160) : ""
                    asynchronous: true
                    visible: status === Image.Ready
                }
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Kirigami.Units.iconSizes.large
                    height: width
                    visible: !img.visible
                    source: tile.fallbackIcon
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                text: tile.text
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
                font: Ui.smallFont
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: tile.subtitle !== ""
                text: tile.subtitle
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
