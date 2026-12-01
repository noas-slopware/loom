import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's device popups, all one setup transaction on the Core (docs: Zone settings): Auto standby,
// Volume limits and Device Setup ("Identify this device"). begin() sends zoneSetupBegin; the controls
// change the open transaction; Save commits it (zoneSetupSave), Cancel, Escape or a click outside
// abort it (zoneSetupCancel).
DDialog {
    id: root
    property string kind: "autoStandby"   // autoStandby | volumeLimits | device
    property string endpoint: ""
    property bool committed: false
    readonly property var ep: (Roon.zoneSetup.endpoints || []).find(e => e.oid === endpoint) || ({})
    readonly property var setup: Roon.zoneSetup.setup || ({})
    readonly property bool ready: !!setup.active && setup.kind === kind && !!setup.loaded
    readonly property var limits: setup.volumeLimits || ({})
    readonly property var device: setup.device || ({})
    readonly property bool dbScale: ((Roon.currentZone.outputs || [])[0] || ({})).volumeType === "db"

    heading: kind === "autoStandby" ? "Auto standby" : kind === "volumeLimits" ? "Volume limits" : "Device Setup"
    dialogWidth: 460

    function begin(k, endpointOid) {
        kind = k;
        endpoint = endpointOid;
        committed = false;
        productFilter.text = "";
        picking = false;
        Roon.muse("zoneSetupBegin", { endpoint: endpointOid, kind: k });
        open();
    }
    onClosed: if (!committed) Roon.muse("zoneSetupCancel")
    function save() { committed = true; Roon.muse("zoneSetupSave"); close(); }
    function standbyLabel(s) {
        if (s === null || s === undefined || s < 0) return "Never";
        if (s < 60) return s + " s";
        if (s < 3600) return Math.round(s / 60) + " min";
        return (s / 3600) + (s === 3600 ? " hour" : " hours");
    }
    function limitText(v) { return Math.round(v * 10) / 10 + (dbScale ? " dB" : ""); }

    property bool picking: false
    Timer { id: filterTimer; interval: 250; onTriggered: Roon.muse("zoneSetupProducts", { filter: productFilter.text.trim() }) }

    // ---- shared: the device this is for ---------------------------------------------------------
    StyledText {
        width: parent.width
        visible: root.ep.name !== undefined
        text: root.ep.name || ""
        font.weight: Ui.fontWeightMedium
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    StyledText {
        width: parent.width
        visible: !!setup.error
        text: "Roon couldn't open the device settings."
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    StyledText {
        width: parent.width
        visible: !root.ready && !setup.error
        text: "Loading…"
        color: Theme.onSurfaceVariant
    }

    // ---- Auto standby ----------------------------------------------------------------------------
    Column {
        width: parent.width
        spacing: Ui.spacingM
        visible: root.kind === "autoStandby" && root.ready
        StyledText {
            width: parent.width
            text: "Roon will automatically set your device to standby if you haven't played anything recently."
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: [-1].concat((root.setup.autoStandby || {}).values || [])
                delegate: DChip {
                    required property var modelData
                    readonly property var cur: (root.setup.autoStandby || {}).seconds
                    text: root.standbyLabel(modelData)
                    selected: modelData < 0 ? (cur === null || cur === undefined) : cur === modelData
                    onClicked: Roon.muse("zoneSetupAutoStandby", { seconds: modelData < 0 ? null : modelData })
                }
            }
        }
    }

    // ---- Volume limits ---------------------------------------------------------------------------
    Column {
        width: parent.width
        spacing: Ui.spacingM
        visible: root.kind === "volumeLimits" && root.ready
        StyledText {
            width: parent.width
            text: "Set volume limits for safe and comfortable listening."
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        StyledText { text: "Comfort limit"; font.weight: Ui.fontWeightMedium }
        StyledText {
            width: parent.width
            text: "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        NumberField {
            from: root.limits.hardMin !== undefined ? root.limits.hardMin : 0
            to: root.limits.hardMax !== undefined ? root.limits.hardMax : 100
            value: root.limits.soft || 0
            unit: root.dbScale ? "dB" : ""
            onCommit: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: root.limits.hardMin, hardMax: root.limits.hardMax, soft: v })
        }
        StyledText { text: "Safety limits"; font.weight: Ui.fontWeightMedium }
        StyledText {
            width: parent.width
            text: "Set limits for minimum and maximum volume that reflect the usable volume range for this device."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Row {
            spacing: Ui.spacingM
            Column {
                spacing: Ui.spacingXS
                StyledText { text: "Minimum"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NumberField {
                    from: root.ep.minVolume !== undefined ? root.ep.minVolume : 0
                    to: root.limits.hardMax !== undefined ? root.limits.hardMax : 100
                    value: root.limits.hardMin || 0
                    unit: root.dbScale ? "dB" : ""
                    onCommit: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: v, hardMax: root.limits.hardMax, soft: root.limits.soft })
                }
            }
            Column {
                spacing: Ui.spacingXS
                StyledText { text: "Maximum"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NumberField {
                    from: root.limits.hardMin !== undefined ? root.limits.hardMin : 0
                    to: root.ep.maxVolume !== undefined ? root.ep.maxVolume : 100
                    value: root.limits.hardMax || 0
                    unit: root.dbScale ? "dB" : ""
                    onCommit: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: root.limits.hardMin, hardMax: v, soft: root.limits.soft })
                }
            }
        }
        StyledText { text: "Device limits"; font.weight: Ui.fontWeightMedium }
        StyledText {
            width: parent.width
            text: "These are the minimum and maximum Volume limits as reported by your device."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        StyledText { text: root.limitText(root.ep.minVolume || 0) + " to " + root.limitText(root.ep.maxVolume || 0) }
    }

    // ---- Device Setup: identify this device ------------------------------------------------------
    Column {
        width: parent.width
        spacing: Ui.spacingM
        visible: root.kind === "device" && root.ready
        Rectangle {
            width: parent.width
            height: idRow.implicitHeight + Ui.spacingL * 2
            radius: Theme.radius("l")
            color: Theme.surfaceContainerHighest
            Row {
                id: idRow
                anchors.fill: parent
                anchors.margins: Ui.spacingL
                spacing: Ui.spacingM
                DIcon { name: "speaker"; anchors.verticalCenter: parent.verticalCenter; color: Theme.primary }
                Column {
                    width: parent.width - 40 - Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText {
                        width: parent.width
                        text: root.device.product && root.device.product.name ? root.device.product.name : "Unidentified device"
                        font.weight: Ui.fontWeightMedium
                    }
                    StyledText {
                        width: parent.width
                        visible: text !== ""
                        text: root.device.product && root.device.product.vendor ? root.device.product.vendor : ""
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                    }
                    StyledText {
                        width: parent.width
                        visible: !!root.device.supportsBridgedProduct
                        text: "Bridge device: " + (root.device.bridgedProduct && root.device.bridgedProduct.name ? root.device.bridgedProduct.name : "Unidentified device")
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                    }
                }
            }
        }
        DButton {
            visible: !!root.device.supportsProduct && !root.picking
            variant: "tonal"
            iconName: "search"
            text: root.device.product && root.device.product.name ? "Not your device?" : "Identify this device"
            onClicked: { root.picking = true; Roon.muse("zoneSetupProducts", { filter: "" }); productFilter.focusAndSelect(); }
        }
        Column {
            width: parent.width
            spacing: Ui.spacingS
            visible: root.picking
            DTextField {
                id: productFilter
                width: parent.width
                placeholder: "Search for your device"
                onEdited: filterTimer.restart()
            }
            Rectangle {
                width: parent.width
                height: Math.min(220, Math.max(48, prodList.contentHeight))
                radius: Theme.radius("m")
                color: Theme.surfaceContainerLow
                clip: true
                ListView {
                    id: prodList
                    anchors.fill: parent
                    model: Roon.zoneSetup.products || []
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Item {
                        required property var modelData
                        width: prodList.width
                        height: 48
                        readonly property bool current: !!root.device.product && root.device.product.oid === modelData.oid
                        Rectangle { anchors.fill: parent; color: current ? Theme.secondaryContainer : "transparent" }
                        StateLayer { hovered: pm.containsMouse; pressed: pm.pressed }
                        Column {
                            anchors.left: parent.left; anchors.leftMargin: Ui.spacingL
                            anchors.right: parent.right; anchors.rightMargin: Ui.spacingL
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.name }
                            StyledText { width: parent.width; text: modelData.vendor + (modelData.roonReady ? " · Roon Ready" : ""); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                        MouseArea { id: pm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Roon.muse("zoneSetupIdentify", { product: modelData.oid }) }
                    }
                }
            }
            StyledText {
                visible: (Roon.zoneSetup.products || []).length === 0
                text: "No devices found."
                color: Theme.onSurfaceVariant
            }
        }
    }

    buttons: [
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { variant: "filled"; text: "Save"; enabled: root.ready; onClicked: root.save() }
    ]
}
