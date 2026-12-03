import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's device popups, all one setup transaction on the Core (docs: Zone settings): Auto standby,
// Volume limits (popup_audio_device_volume_limits) and Device setup (dialog_audio_device_setup).
// begin() sends zoneSetupBegin; the controls change the open transaction; Save commits it
// (zoneSetupSave, sensitive with unsaved changes), Cancel, Escape or a click outside abort it
// (zoneSetupCancel).
DDialog {
    id: root
    property string kind: "autoStandby"   // autoStandby | volumeLimits | device
    property string endpoint: ""
    property bool committed: false
    property bool advanced: false
    readonly property var ep: (Roon.zoneSetup.endpoints || []).find(e => e.oid === endpoint) || ({})
    readonly property var setup: Roon.zoneSetup.setup || ({})
    readonly property bool ready: !!setup.active && setup.kind === kind && !!setup.loaded
    readonly property var limits: setup.volumeLimits || ({})
    readonly property var device: setup.device || ({})
    readonly property var fields: device.fields || []
    readonly property var output: (Roon.currentZone.outputs || []).find(o => o.endpointOid === endpoint) || ((Roon.currentZone.outputs || [])[0] || ({}))
    readonly property bool dbScale: output.controlType === "DigitalAttenuationDb" || output.volumeType === "db"

    heading: kind === "autoStandby" ? "Auto standby" : kind === "volumeLimits" ? "Volume limits" : "Device setup"
    dialogWidth: kind === "device" ? 520 : 460

    function begin(k, endpointOid) {
        kind = k;
        endpoint = endpointOid;
        committed = false;
        advanced = false;
        Roon.muse("zoneSetupBegin", { endpoint: endpointOid, kind: k });
        open();
    }
    // Settings > Audio's device menu: the same dialog on a device row (zoneSetupBeginDevice).
    function beginDevice(deviceOid) {
        kind = "device";
        endpoint = "";
        committed = false;
        advanced = false;
        Roon.muse("zoneSetupBeginDevice", { oid: deviceOid });
        open();
    }
    function openPicker(bridged) {
        picker.begin({ bridged: bridged, device: device.deviceOid || "", deviceName: bridged ? device.bridgedDeviceName : device.deviceName,
                       product: bridged ? device.bridgedProduct : device.product });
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
    // A QVariantList arrives as an array-like, not a JS Array (Array.isArray is false).
    function listOf(v) { return v && typeof v === "object" && v.length !== undefined ? Array.prototype.slice.call(v) : []; }
    function setField(key, value) { Roon.muse("zoneSetupSet", { field: key, value: value }); }
    function setLimits(min, max, soft) { Roon.muse("zoneSetupVolumeLimits", { hardMin: min, hardMax: max, soft: soft }); }
    component Head: StyledText { font.weight: Ui.fontWeightMedium }
    component Help: StyledText { width: parent ? parent.width : 0; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }

    DevicePickerDialog { id: picker }

    // ---- shared: the device this is for ---------------------------------------------------------
    StyledText {
        width: parent.width
        visible: root.kind !== "device" && root.kind !== "volumeLimits" && root.ep.name !== undefined
        text: root.ep.name || ""
        font.weight: Ui.fontWeightMedium
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    StyledText {
        width: parent.width
        visible: !!setup.error
        text: "Loom couldn't open the device settings."
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    LoadingState { compact: true; visible: !root.ready && !setup.error; width: parent.width }

    // ---- Auto standby ----------------------------------------------------------------------------
    Column {
        width: parent.width
        spacing: Ui.spacingM
        visible: root.kind === "autoStandby" && root.ready
        Help { text: "Roon will automatically set your device to standby if you haven't played anything recently."; font.pixelSize: Ui.fontSizeMedium }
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
        Row {
            width: parent.width
            spacing: Ui.spacingS
            StyledText {
                width: parent.width - resetLink.width - Ui.spacingS
                textFormat: Text.StyledText
                text: "Set volume limits for safe and comfortable listening."
                linkColor: Theme.primary
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                onLinkActivated: link => Ui.openWeb(link)
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            // Roon's title link "Reset": the device's own range, the comfort limit at the top.
            DButton { id: resetLink; anchors.verticalCenter: parent.verticalCenter; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Reset"; enabled: !!root.limits.canReset; onClicked: Roon.muse("zoneSetupVolumeLimitsReset") }
        }
        Row {
            spacing: Ui.spacingM
            DIcon { name: "speaker"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
            StyledText { text: root.ep.name || ""; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
        }
        Head { text: "Comfort limit" }
        Help { text: "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit." }
        // The comfort handle between the safety limits; the part above it is the red zone.
        Item {
            id: limitSlider
            width: parent.width
            height: 40
            readonly property real lo: root.limits.hardMin !== undefined ? root.limits.hardMin : 0
            readonly property real hi: root.limits.hardMax !== undefined ? root.limits.hardMax : 100
            readonly property real soft: root.limits.soft !== undefined ? root.limits.soft : hi
            property real dragSoft: soft
            readonly property real shown: drag.pressed ? dragSoft : soft
            readonly property real ratio: hi > lo ? Math.max(0, Math.min(1, (shown - lo) / (hi - lo))) : 1
            function valueAt(x) { return Math.round((lo + Math.max(0, Math.min(1, x / width)) * (hi - lo)) * 2) / 2; }
            Rectangle { y: 16; width: parent.width; height: 8; radius: 4; color: Theme.withAlpha(Theme.error, 0.35) }
            Rectangle { y: 16; width: parent.width * limitSlider.ratio; height: 8; radius: 4; color: Theme.primary }
            Rectangle {
                x: Math.max(0, Math.min(parent.width - width, parent.width * limitSlider.ratio - width / 2))
                y: 6
                width: 6; height: 28; radius: 3
                color: Theme.primary
            }
            MouseArea {
                id: drag
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onPressed: m => limitSlider.dragSoft = limitSlider.valueAt(m.x)
                onPositionChanged: m => limitSlider.dragSoft = limitSlider.valueAt(m.x)
                onReleased: root.setLimits(limitSlider.lo, limitSlider.hi, limitSlider.dragSoft)
            }
        }
        Row {
            width: parent.width
            StyledText { width: parent.width / 3; text: root.limitText(limitSlider.lo); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width / 3; horizontalAlignment: Text.AlignHCenter; text: root.limitText(limitSlider.shown); font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width / 3; horizontalAlignment: Text.AlignRight; text: root.limitText(limitSlider.hi); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        }
        Head { text: "Safety limits"; topPadding: Ui.spacingS }
        Help { text: "Set limits for minimum and maximum volume that reflect the usable volume range for this device." }
        Row {
            spacing: Ui.spacingM
            Column {
                spacing: Ui.spacingXS
                StyledText { text: "Min"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NumberField {
                    from: root.ep.minVolume !== undefined ? root.ep.minVolume : 0
                    to: root.limits.hardMax !== undefined ? root.limits.hardMax : 100
                    value: root.limits.hardMin || 0
                    unit: root.dbScale ? "dB" : ""
                    onCommit: v => root.setLimits(v, root.limits.hardMax, Math.max(v, root.limits.soft))
                }
            }
            Column {
                spacing: Ui.spacingXS
                StyledText { text: "Max"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                NumberField {
                    from: root.limits.hardMin !== undefined ? root.limits.hardMin : 0
                    to: root.ep.maxVolume !== undefined ? root.ep.maxVolume : 100
                    value: root.limits.hardMax || 0
                    unit: root.dbScale ? "dB" : ""
                    onCommit: v => root.setLimits(root.limits.hardMin, v, Math.min(v, root.limits.soft))
                }
            }
        }
        Head { text: "Device limits"; topPadding: Ui.spacingS }
        Help { text: "These are the minimum and maximum Volume limits as reported by your device." }
        Row {
            spacing: Ui.spacingXXL
            Column {
                StyledText { text: "Min"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                StyledText { text: root.limitText(root.ep.minVolume || 0); font.pixelSize: Ui.fontSizeXLarge }
            }
            Column {
                StyledText { text: "Max"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                StyledText { text: root.limitText(root.ep.maxVolume || 0); font.pixelSize: Ui.fontSizeXLarge }
            }
        }
    }

    // ---- Device setup ---------------------------------------------------------------------------
    Column {
        width: parent.width
        spacing: Ui.spacingM
        visible: root.kind === "device" && root.ready
        // Product header(s): "Audio device" (or "Bridge device"), the product, the device name, Identify.
        Repeater {
            model: [false].concat(root.device.supportsBridgedProduct ? [true] : [])
            delegate: Rectangle {
                id: prod
                required property var modelData
                readonly property bool isBridged: modelData
                readonly property var product: (isBridged ? root.device.bridgedProduct : root.device.product) || ({})
                readonly property bool canIdentify: isBridged ? !!root.device.supportsBridgedProduct : !!root.device.supportsProduct
                width: parent.width
                height: prodRow.implicitHeight + Ui.spacingL * 2
                radius: Theme.radius("l")
                color: Theme.surfaceContainerHighest
                Row {
                    id: prodRow
                    anchors.fill: parent
                    anchors.margins: Ui.spacingL
                    spacing: Ui.spacingM
                    CoverArt { width: 56; height: 56; imageKey: prod.product.lineArt || ""; placeholderIcon: "speaker"; anchors.verticalCenter: parent.verticalCenter }
                    Column {
                        width: parent.width - 56 - Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { text: prod.isBridged || (!prod.isBridged && root.device.supportsBridgedProduct) ? (prod.isBridged ? "Audio device" : "Bridge device") : "Audio device"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        StyledText { width: parent.width; text: prod.product.name || "Unidentified device"; font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; visible: text !== ""; text: (prod.isBridged ? root.device.bridgedDeviceName : root.device.deviceName) || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        LinkText {
                            visible: prod.canIdentify
                            text: prod.product.name ? "Not your device?" : "Identify this device"
                            color: Theme.primary
                            font.pixelSize: Ui.fontSizeSmall
                            onActivated: root.openPicker(prod.isBridged)
                        }
                    }
                }
            }
        }
        Repeater {
            model: root.fields.filter(f => !f.advanced)
            delegate: FieldRow { required property var modelData; field: modelData; width: parent.width }
        }
        DButton {
            visible: root.fields.some(f => !!f.advanced)
            variant: "text"
            iconName: root.advanced ? "arrow_drop_up" : "arrow_drop_down"
            iconTrailing: true
            text: root.advanced ? "Hide advanced" : "Show advanced"
            onClicked: root.advanced = !root.advanced
        }
        Repeater {
            model: root.advanced ? root.fields.filter(f => !!f.advanced) : []
            delegate: FieldRow { required property var modelData; field: modelData; width: parent.width }
        }
    }

    // One Device setup field (setup.device.fields[]): a switch, a dropdown, a number, or the
    // external source controls list.
    component FieldRow: Column {
        id: fr
        property var field: ({})
        spacing: Ui.spacingXS
        Row {
            width: parent.width
            spacing: Ui.spacingM
            StyledText {
                width: parent.width - ctrl.width - Ui.spacingM
                text: fr.field.label || ""
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                id: ctrl
                width: fr.field.kind === "switch" ? sw.width : fr.field.kind === "sources" ? 0 : 220
                height: fr.field.kind === "switch" ? sw.height : fr.field.kind === "sources" ? 0 : 44
                anchors.verticalCenter: parent.verticalCenter
                DToggle {
                    id: sw
                    visible: fr.field.kind === "switch"
                    enabled: !fr.field.locked
                    checked: !!fr.field.value
                    onToggled: on => root.setField(fr.field.key, on)
                }
                ChoiceField {
                    visible: fr.field.kind === "choice"
                    anchors.fill: parent
                    fieldWidth: 220
                    enabled: !fr.field.locked
                    options: fr.field.options || []
                    value: fr.field.value
                    onChoose: v => root.setField(fr.field.key, v)
                }
                DTextField {
                    id: num
                    visible: fr.field.kind === "number"
                    anchors.fill: parent
                    placeholder: fr.field.placeholder || ""
                    text: fr.field.value === null || fr.field.value === undefined ? "" : String(fr.field.value)
                    onAccepted: root.setField(fr.field.key, text.trim() === "" ? null : Number(text.trim()))
                }
            }
        }
        Help { visible: !!fr.field.help; text: fr.field.help || "" }
        // External source controls: the set ones with a remove button, then "Add external source control".
        Column {
            visible: fr.field.kind === "sources"
            width: parent.width
            spacing: Ui.spacingXS
            readonly property var set: root.listOf(fr.field.value)
            readonly property var opts: fr.field.options || []
            Repeater {
                model: parent.set
                delegate: Row {
                    required property var modelData
                    width: parent.width
                    spacing: Ui.spacingS
                    readonly property var opt: (fr.field.options || []).find(o => o.value === modelData) || ({ label: String(modelData) })
                    StyledText { width: parent.width - 40 - Ui.spacingS; text: opt.label; anchors.verticalCenter: parent.verticalCenter }
                    DIconButton { icon: "close"; tooltip: "Remove"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.setField(fr.field.key, root.listOf(fr.field.value).filter(v => v !== modelData)) }
                }
            }
            DButton {
                id: addSrc
                visible: parent.opts.some(o => parent.set.indexOf(o.value) < 0)
                variant: "text"
                iconName: "add"
                text: fr.field.addLabel || "Add external source control"
                onClicked: srcMenu.open()
                DMenu {
                    id: srcMenu
                    y: addSrc.height
                    items: (fr.field.options || []).filter(o => root.listOf(fr.field.value).indexOf(o.value) < 0).map(o => ({ text: o.label, action: String(o.value) }))
                    onTriggered: a => {
                        const o = (fr.field.options || []).find(x => String(x.value) === a);
                        if (o) root.setField(fr.field.key, root.listOf(fr.field.value).concat([o.value]));
                    }
                }
            }
        }
    }

    buttons: [
        // Roon's "Load defaults" title link: the device's defaults into the open setup.
        DButton { visible: root.kind === "device" && root.ready; variant: "text"; iconName: "restart_alt"; text: "Load defaults"; onClicked: Roon.muse("zoneSetupRestoreDefaults") },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { variant: "filled"; text: "Save"; enabled: root.ready && (root.kind === "autoStandby" || !!root.setup.hasUnsavedChanges); onClicked: root.save() }
    ]
}
