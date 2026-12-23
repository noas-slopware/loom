import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Headphone presets from OPRA: search, or a manufacturer, then a model, then one of its presets.
SheetDialog {
    id: root
    title: product ? product.name : vendor ? vendor.name : "Select your headphones"
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 30
    preferredHeight: Router.window ? Router.window.height * 0.85 : -1
    property var vendors: []
    property var products: []
    property var eqs: []
    property var vendor: null
    property var product: null
    property string terms: ""        // what the lists were searched for
    property string error: ""
    property bool loading: false
    property int asked: 0
    onOpened: { vendor = null; product = null; search.text = ""; find(); }

    function load(args, take) {
        const mine = ++asked;
        loading = true;
        error = "";
        ArcApi.request("opra", args, (ok, r) => {
            if (mine !== root.asked)
                return;               // a newer question is out
            root.loading = false;
            if (ok)
                take(r);
            else
                root.error = String(r);
        });
    }
    function find() {
        terms = search.text.trim();
        load(terms ? { op: "search", q: terms } : { op: "vendors" }, r => { root.vendors = r.vendors || []; root.products = r.products || []; });
    }
    function openVendor(v) { vendor = v; products = []; load({ op: "products", vendorId: v.id }, r => root.products = r.products || []); }
    function openProduct(p) { product = p; eqs = []; load({ op: "eqs", productId: p.id }, r => root.eqs = r.eqs || []); }
    function back() {
        if (product) {
            product = null;
            if (vendor) openVendor(vendor);
        } else {
            vendor = null;
            find();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Button {
            visible: !!root.vendor || !!root.product
            flat: true
            icon.name: "go-previous"
            text: root.product && root.vendor ? root.vendor.name : "All headphones"
            onClicked: root.back()
        }
        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            visible: !root.vendor && !root.product
            placeholderText: "Model or manufacturer"
            onAccepted: root.find()
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.error !== ""
            type: Kirigami.MessageType.Error
            text: root.error
        }
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.loading; running: visible && root.opened }

        GridLayout {
            id: grid
            Layout.fillWidth: true
            visible: !root.vendor && !root.product && !root.loading
            columns: Math.max(2, Math.floor(root.width / (Kirigami.Units.gridUnit * 7.5)))
            columnSpacing: Kirigami.Units.smallSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.vendors
                delegate: Controls.ItemDelegate {
                    id: v
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: modelData.name || ""
                    onClicked: root.openVendor(modelData)
                    contentItem: ColumnLayout {
                        Image {
                            id: logo
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                            source: v.modelData.logo || ""
                            sourceSize.width: 200
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            Kirigami.Icon { anchors.centerIn: parent; width: Kirigami.Units.iconSizes.medium; height: width; source: "audio-headphones-symbolic"; visible: logo.status !== Image.Ready }
                        }
                        Controls.Label { Layout.fillWidth: true; text: v.text; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight }
                    }
                }
            }
        }
        Repeater {
            model: root.product || root.loading ? [] : root.products
            delegate: Controls.ItemDelegate {
                id: p
                required property var modelData
                Layout.fillWidth: true
                text: (root.vendor || !modelData.vendor ? "" : modelData.vendor + " ") + (modelData.name || "")
                onClicked: root.openProduct(modelData)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Image {
                        id: photo
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                        source: p.modelData.image || ""
                        sourceSize.width: 120
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        Kirigami.Icon { anchors.centerIn: parent; width: Kirigami.Units.iconSizes.medium; height: width; source: "audio-headphones-symbolic"; visible: photo.status !== Image.Ready }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: p.text; elide: Text.ElideRight }
                        Controls.Label {
                            visible: text !== ""
                            text: ({ over_the_ear: "Over-ear", on_ear: "On-ear", in_ear: "In-ear", earbuds: "Earbuds" })[p.modelData.subtype] || ""
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
        }
        Repeater {
            model: root.product && !root.loading ? root.eqs : []
            delegate: Controls.ItemDelegate {
                id: e
                required property var modelData
                Layout.fillWidth: true
                text: "Preset by " + (modelData.author || "")
                onClicked: ArcApi.request("selectHeadphoneEq", { eqId: modelData.id }, (ok, r) => { if (ok) root.close(); else root.error = String(r); })
                contentItem: ColumnLayout {
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: e.text; elide: Text.ElideRight }
                    Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: e.modelData.details || ""; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !root.loading && root.error === "" && text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.product ? (root.eqs.length === 0 ? "No presets for these headphones." : "")
                : root.products.length === 0 && (root.vendor || (root.terms !== "" && root.vendors.length === 0)) ? "No headphones found." : ""
        }
    }
}
