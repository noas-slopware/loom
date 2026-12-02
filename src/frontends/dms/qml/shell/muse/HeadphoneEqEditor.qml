import QtQuick
import Loom

// Roon's headphone EQ (the Open Headphone DB, settings_dsp.broo:3017-3790): the selected preset on top
// ("Selected", product, vendor, author, details, Clear, Update, Export to Parametric EQ), then three
// steps: manufacturer cards (logo + name), that manufacturer's products (line art, "<n> preset(s)"),
// the product's presets (author, details, Select), with the breadcrumb "All manufacturers" > vendor >
// product and a search box. `dspHeadphoneLoad` goes out when the editor opens; lists come in
// dspHeadphoneDb after dspHeadphoneBrowse.
Column {
    id: root
    property var item
    property var eqPresets: []
    readonly property var db: Roon.dspHeadphoneDb || ({})
    readonly property var sel: item && item.selected ? item.selected : null
    readonly property var upd: item && item.updatedPreset ? item.updatedPreset : null
    readonly property string vendorOid: db.vendor && db.vendor !== "0" ? String(db.vendor) : ""
    readonly property string query: db.query || ""
    readonly property bool picking: vendorOid !== "" || query !== ""
    property string vendorName: ""
    property var product: null     // the product whose presets are listed (PickingEQ)
    readonly property string err: item ? item.loadErrorText || "" : ""
    spacing: Ui.spacingM
    Component.onCompleted: if (item) Roon.muse("dspHeadphoneLoad", { oid: item.subOid })
    function browse(extra) { product = null; Roon.muse("dspHeadphoneBrowse", Object.assign({ oid: item.subOid }, extra || {})); }
    function openVendor(oid, name) { search.text = ""; vendorName = name; browse({ vendor: oid }); }
    function home() { search.text = ""; vendorName = ""; browse(); }
    function setPreset(oid) { Roon.muse("dspHeadphoneSetPreset", { oid: item.subOid, preset: oid }); }
    function art(key, size) { return key ? Roon.artUrl(key, size) : ""; }

    // --- the selected preset -----------------------------------------------------------------
    Rectangle {
        visible: !!root.sel
        width: root.width
        height: selCol.implicitHeight + Ui.spacingL * 2
        radius: Theme.radius("l")
        color: Theme.secondaryContainer
        Column {
            id: selCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Ui.spacingL
            spacing: 2
            StyledText { text: "Selected"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSecondaryContainer }
            StyledText { width: parent.width; text: root.sel ? root.sel.product || "" : ""; font.pixelSize: Ui.fontSizeXLarge; color: Theme.onSecondaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LinkText { text: root.sel ? root.sel.vendor || "" : ""; color: Theme.onSecondaryContainer; onActivated: root.openVendor(root.sel.vendorOid || "", root.sel.vendor) ; linkEnabled: !!(root.sel && root.sel.vendorOid) }
            StyledText { width: parent.width; text: "Preset created by " + (root.sel ? root.sel.author || "" : ""); font.weight: Ui.fontWeightBold; color: Theme.onSecondaryContainer }
            StyledText { visible: !!(root.sel && root.sel.details); width: parent.width; text: root.sel ? root.sel.details || "" : ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSecondaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Row {
                visible: !!root.upd
                spacing: Ui.spacingS
                topPadding: Ui.spacingS
                DIcon { name: "info"; size: Ui.iconSizeMedium; color: Theme.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                StyledText { text: "There's an updated version of this preset"; color: Theme.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                DButton { variant: "text"; text: "Update"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: root.setPreset(root.upd.oid) }
            }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                topPadding: Ui.spacingS
                DButton { variant: "filled"; iconName: "ios_share"; text: "Export to Parametric EQ"; buttonHeight: Ui.buttonHeightXS; onClicked: exportName.ask((root.sel.author || "") + " - " + (root.sel.product || "")) }
                DButton { variant: "text"; text: "Clear"; buttonHeight: Ui.buttonHeightXS; onClicked: root.setPreset(null) }
            }
        }
    }

    // --- load errors ---------------------------------------------------------------------------
    Row {
        visible: root.err !== ""
        width: parent.width
        spacing: Ui.spacingS
        DIcon { id: errIcon; name: "error"; color: Theme.error; size: Ui.iconSizeMedium }
        StyledText { width: parent.width - errIcon.width - Ui.spacingS; text: root.err; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    }
    StyledText {
        visible: !!root.item && root.item.loadStatus === "IsLoading"
        text: "Loading..."
        color: Theme.onSurfaceVariant
    }

    // --- breadcrumb and search ----------------------------------------------------------------
    Flow {
        width: parent.width
        spacing: Ui.spacingXS
        LinkText { text: "All manufacturers"; color: root.picking || root.product ? Theme.primary : Theme.onSurface; linkEnabled: root.picking || !!root.product; onActivated: root.home() }
        DIcon { visible: root.vendorOid !== ""; name: "chevron_right"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; height: 20 }
        LinkText { visible: root.vendorOid !== ""; text: root.vendorName; color: root.product ? Theme.primary : Theme.onSurface; linkEnabled: !!root.product; onActivated: root.product = null }
        DIcon { visible: !!root.product; name: "chevron_right"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; height: 20 }
        StyledText { visible: !!root.product; text: root.product ? root.product.name : "" }
    }
    DTextField {
        id: search
        visible: !root.product
        width: parent.width
        placeholder: root.vendorOid !== "" ? "Search by model name" : "Search by model name or manufacturer"
        onEdited: delay.restart()
        onAccepted: { delay.stop(); root.runSearch(); }
        Timer { id: delay; interval: 350; onTriggered: root.runSearch() }
    }
    function runSearch() {
        const q = search.text.trim();
        if (q === "") { if (vendorOid !== "") browse({ vendor: vendorOid }); else browse(); }
        else browse(vendorOid !== "" ? { vendor: vendorOid, query: q } : { query: q });
    }
    Row {
        visible: root.query !== "" && !root.product && (root.db.products || []).length === 0
        spacing: Ui.spacingS
        StyledText { text: "No matches for \"" + root.query + "\"."; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
        DButton { variant: "text"; text: "Reset"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: { search.text = ""; root.runSearch(); } }
    }

    // --- PickingVendor: manufacturer cards ----------------------------------------------------
    Flow {
        visible: !root.picking && !root.product
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.picking ? [] : root.db.vendors || []
            delegate: Rectangle {
                id: vc
                required property var modelData
                width: Ui.compact ? (root.width - Ui.spacingS) / 2 : 148
                height: 112
                radius: Theme.radius("m")
                color: Theme.surfaceContainerLow
                StateLayer { hovered: vMouse.containsMouse; pressed: vMouse.pressed }
                MouseArea { id: vMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.openVendor(vc.modelData.oid, vc.modelData.name) }
                Image {
                    id: logo
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Ui.spacingM
                    width: parent.width - Ui.spacingL * 2
                    height: 56
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    source: root.art(vc.modelData.image, 200)
                }
                DIcon { visible: logo.status !== Image.Ready; anchors.centerIn: logo; name: "headphones"; color: Theme.onSurfaceVariant }
                StyledText { anchors.bottom: parent.bottom; anchors.bottomMargin: Ui.spacingS; width: parent.width; horizontalAlignment: Text.AlignHCenter; leftPadding: Ui.spacingS; rightPadding: Ui.spacingS; text: vc.modelData.name }
            }
        }
    }

    // --- PickingProduct: the products ---------------------------------------------------------
    Column {
        visible: root.picking && !root.product
        width: parent.width
        spacing: 2
        Repeater {
            model: root.picking ? root.db.products || [] : []
            delegate: ListRow {
                id: pr
                required property var modelData
                required property int index
                width: root.width
                height: 64
                first: index === 0
                last: index === (root.db.products || []).length - 1
                restColor: Theme.surfaceContainerLow
                onClicked: { root.product = pr.modelData; if (root.vendorOid === "") root.vendorName = pr.modelData.vendor || ""; }
                Image {
                    id: lineArt
                    width: 44
                    height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    source: root.art(pr.modelData.image, 120)
                }
                DIcon { visible: lineArt.status !== Image.Ready; anchors.centerIn: lineArt; name: "headphones"; color: Theme.onSurfaceVariant }
                Column {
                    anchors.left: lineArt.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: (root.vendorOid === "" && pr.modelData.vendor ? pr.modelData.vendor + " " : "") + pr.modelData.name }
                    StyledText { width: parent.width; text: (pr.modelData.count || 0) + ((pr.modelData.count || 0) === 1 ? " preset" : " presets"); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
            }
        }
    }

    // --- PickingEQ: the product's presets -----------------------------------------------------
    Column {
        visible: !!root.product
        width: parent.width
        spacing: 2
        StyledText {
            visible: !!root.product && (root.product.presets || []).length === 0
            width: parent.width
            text: "No presets found for this headphone model"
            color: Theme.onSurfaceVariant
        }
        Repeater {
            model: root.product ? root.product.presets || [] : []
            delegate: ListRow {
                id: ps
                required property var modelData
                required property int index
                readonly property bool chosen: !!root.sel && root.sel.oid === modelData.oid
                width: root.width
                height: psCol.implicitHeight + Ui.spacingM * 2
                first: index === 0
                last: index === (root.product.presets || []).length - 1
                selected: chosen
                restColor: Theme.surfaceContainerLow
                onClicked: root.setPreset(ps.modelData.oid)
                Column {
                    id: psCol
                    anchors.left: parent.left
                    anchors.right: selBtn.left
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: ps.modelData.author || ""; font.weight: Ui.fontWeightBold }
                    StyledText { visible: text !== ""; width: parent.width; text: [ps.modelData.type, ps.modelData.details].filter(x => !!x).join(" · "); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
                DButton { id: selBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "text"; text: ps.chosen ? "Selected" : "Select"; enabled: !ps.chosen; buttonHeight: Ui.buttonHeightXS; onClicked: root.setPreset(ps.modelData.oid) }
            }
        }
    }

    // Roon's footer attribution.
    Row {
        spacing: Ui.spacingL
        LinkText { text: "Distributed by OPRA from Roon"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink("https://go.roonlabs.com/Roon/OPRA_attribution") }
        LinkText { text: "About OPRA"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink("https://go.roonlabs.com/Roon/OPRA") }
    }
    Row {
        spacing: Ui.spacingS
        DButton { variant: "text"; text: "Use custom repo"; buttonHeight: Ui.buttonHeightXS; onClicked: repoPrompt.ask(root.item ? root.item.customUrl || "" : "") }
        DButton { visible: !!(root.item && root.item.customUrl); variant: "text"; text: "Clear Custom Repo"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.muse("dspHeadphoneSetCustomUrl", { oid: root.item.subOid, url: "" }) }
    }
    // Roon's dialog_ohd_export_to_parametric: "Name", prefilled "<author> - <product>", overwrite asks.
    PresetNameDialog {
        id: exportName
        heading: "Save parametric EQ preset"
        label: "Name"
        names: (root.eqPresets || []).map(p => p.name)
        onSaved: name => Roon.muse("dspHeadphoneExport", { oid: root.item.subOid, name: name })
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
