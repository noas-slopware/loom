import QtQuick
import Loom

// Headphone presets from OPRA: search, or a manufacturer, then a model, then one of its presets.
DDialog {
    id: root
    heading: product ? product.name : vendor ? vendor.name : "Select your headphones"
    dialogWidth: 640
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
    readonly property bool top: !vendor && !product

    component Picture: Item {
        property alias source: img.source
        Image { id: img; anchors.fill: parent; sourceSize.width: 200; fillMode: Image.PreserveAspectFit; asynchronous: true }
        DIcon { anchors.centerIn: parent; name: "headphones"; color: Theme.onSurfaceVariant; visible: img.status !== Image.Ready }
    }

    DButton { visible: !root.top; variant: "text"; buttonHeight: Ui.buttonHeightXS; iconName: "arrow_back"; text: root.product && root.vendor ? root.vendor.name : "All headphones"; onClicked: root.back() }
    DTextField { id: search; visible: root.top; width: parent.width; toolbar: true; placeholder: "Model or manufacturer"; onAccepted: root.find() }
    StyledText { visible: root.error !== ""; width: parent.width; text: root.error; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    LoadingState { visible: root.loading; compact: true; width: parent.width; running: visible && root.opened }

    Grid {
        id: grid
        visible: root.top && !root.loading && root.vendors.length > 0
        width: parent.width
        columns: Math.max(2, Math.floor(width / 136))
        spacing: Ui.spacingS
        Repeater {
            model: root.vendors
            delegate: Rectangle {
                id: v
                required property var modelData
                width: (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns
                height: 104
                radius: Theme.radius("m")
                color: Theme.surfaceContainerLow
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name || ""
                Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.openVendor(modelData); ev.accepted = true; } }
                StateLayer { radius: v.radius; hovered: vMouse.containsMouse || v.activeFocus; pressed: vMouse.pressed }
                MouseArea { id: vMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.openVendor(v.modelData) }
                Picture { x: Ui.spacingM; y: Ui.spacingM; width: parent.width - x * 2; height: 48; source: v.modelData.logo || "" }
                StyledText { x: Ui.spacingS; width: parent.width - x * 2; anchors.bottom: parent.bottom; anchors.bottomMargin: Ui.spacingS; horizontalAlignment: Text.AlignHCenter; text: v.modelData.name || "" }
            }
        }
    }
    Column {
        visible: !root.loading && children.length > 1
        width: parent.width
        spacing: 2
        Repeater {
            id: productList
            model: root.product || root.loading ? [] : root.products
            delegate: SettingRow {
                id: p
                required property var modelData
                required property int index
                first: index === 0
                last: index === productList.count - 1
                interactive: true
                title: (root.vendor || !modelData.vendor ? "" : modelData.vendor + " ") + (modelData.name || "")
                detail: ({ over_the_ear: "Over-ear", on_ear: "On-ear", in_ear: "In-ear", earbuds: "Earbuds" })[modelData.subtype] || ""
                onClicked: root.openProduct(modelData)
                trailing: Picture { width: 48; height: 48; source: p.modelData.image || "" }
            }
        }
        Repeater {
            id: eqList
            model: root.product && !root.loading ? root.eqs : []
            delegate: SettingRow {
                required property var modelData
                required property int index
                first: index === 0
                last: index === eqList.count - 1
                interactive: true
                title: "Preset by " + (modelData.author || "")
                detail: modelData.details || ""
                onClicked: ArcApi.request("selectHeadphoneEq", { eqId: modelData.id }, (ok, r) => { if (ok) root.close(); else root.error = String(r); })
            }
        }
    }
    StyledText {
        visible: !root.loading && root.error === "" && text !== ""
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        color: Theme.onSurfaceVariant
        text: root.product ? (root.eqs.length === 0 ? "No presets for these headphones." : "")
            : root.products.length === 0 && (root.vendor || (root.terms !== "" && root.vendors.length === 0)) ? "No headphones found." : ""
    }
    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
