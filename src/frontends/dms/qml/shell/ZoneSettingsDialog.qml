import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Zone settings (name, crossfade, volume leveling) and Sleep timer, as one M3 basic
// dialog: surfaceContainerHigh, corner XL, headline + sections, text buttons at the end.
Popup {
    id: root
    focus: true
    property string mode: "settings"   // "settings" | "sleep"
    readonly property var zs: Roon.zoneSettings
    readonly property var endpoints: Roon.zoneSetup.endpoints || []
    readonly property string zoneIconKey: (Roon.zoneSetup.zone || {}).iconKey || "default"
    // Roon's zone icon keys (ui.broox *_icon assets) and the Material symbol that stands for each.
    readonly property var zoneIcons: [
        ["default", "speaker"], ["animalhead", "pets"], ["basketball", "sports_basketball"], ["bathtub", "bathtub"], ["bed", "bed"], ["bed2", "bed"],
        ["bedroom", "bed"], ["beermug", "sports_bar"], ["bookshelf", "shelves"], ["boombox", "radio"], ["boy", "boy"], ["bunkbed", "single_bed"],
        ["car", "directions_car"], ["chair", "chair"], ["coffee", "coffee"], ["desk", "desk"], ["desk2", "desk"], ["desk3", "desk"],
        ["diningroom", "dining"], ["dog", "pets"], ["doghouse", "cottage"], ["earbuds", "earbuds"], ["fireplace", "fireplace"],
        ["football", "sports_football"], ["gameroom", "sports_esports"], ["garage", "garage"], ["garden", "yard"], ["girl", "girl"],
        ["grill", "outdoor_grill"], ["headphones", "headphones"], ["hometheater", "theaters"], ["hoop", "sports_basketball"], ["house", "home"],
        ["jacuzzi", "hot_tub"], ["laptop", "laptop"], ["listeningroom", "speaker_group"], ["livingroom", "weekend"], ["man", "man"],
        ["martini", "local_bar"], ["pan", "skillet"], ["patio", "deck"], ["phone", "smartphone"], ["pool", "pool"], ["rooftop", "roofing"],
        ["saw", "carpenter"], ["shower", "shower"], ["silverware", "restaurant"], ["sink", "faucet"], ["sofa", "weekend"], ["tablet", "tablet"],
        ["theater", "theaters"], ["theater2", "theaters"], ["toilet", "wc"], ["tv", "tv"], ["weights", "fitness_center"], ["woman", "woman"]
    ]
    function iconSymbol(key) {
        for (let i = 0; i < zoneIcons.length; i++)
            if (zoneIcons[i][0] === key) return zoneIcons[i][1];
        return "speaker";
    }
    // Screenshot hooks: the sub-dialogs.
    function hook(which) {
        const e = endpoints.length ? endpoints[0].oid : "";
        if (which === "icons") iconDialog.open();
        else if (which === "standby") devSetup.begin("autoStandby", e);
        else if (which === "limits") devSetup.begin("volumeLimits", e);
        else if (which === "device" || which === "picker") { devSetup.begin("device", e); if (which === "picker") { devSetup.picking = true; Roon.muse("zoneSetupProducts", { filter: "" }); } }
    }
    function limitText(v) { return String(Math.round((v || 0) * 10) / 10); }
    component DeviceRow: Item {
        id: dr
        property string title
        property string detail
        property string value
        property string button
        signal activated
        width: parent ? parent.width : 0
        height: drCol.implicitHeight + Ui.spacingXS
        Column {
            id: drCol
            anchors.left: parent.left
            anchors.right: drBtn.left
            anchors.rightMargin: Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: dr.title }
            StyledText { width: parent.width; visible: text !== ""; text: dr.detail; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            StyledText { width: parent.width; visible: text !== ""; text: dr.value; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        DButton { id: drBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: dr.button; onClicked: dr.activated() }
    }
    modal: true
    width: Math.min(520, parent ? parent.width - 48 : 520)
    // Centred as the (taller) settings dialog would be, in both modes: the title stays put
    // when the same dialog opens as Sleep timer.
    readonly property real bodyMax: parent ? parent.height - Ui.spacingXL * 2 - topPadding - bottomPadding - title.implicitHeight - buttons.implicitHeight - Ui.spacingL * 3 : 600
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.max(Ui.spacingXL, Math.round((parent.height - (topPadding + bottomPadding + title.implicitHeight + Math.min(settingsSection.implicitHeight, bodyMax) + buttons.implicitHeight + Ui.spacingL * 3)) / 2)) : 0
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    // Only a name she actually edited is sent (a zone update while open changes nothing).
    property bool nameEdited: false
    onAboutToShow: { nameField.text = zs.name || ""; nameEdited = false; }
    onOpened: if (mode === "settings") nameField.forceActiveFocus()
    // The name is kept however the dialog closes (Done, Enter, Escape, a click outside), like the
    // crossfade and leveling choices that apply at once.
    function commitName() {
        if (mode === "settings" && nameEdited && nameField.text.trim() !== "" && nameField.text.trim() !== (zs.name || ""))
            Roon.zoneSetting("name", nameField.text.trim());
        nameEdited = false;
    }
    onAboutToHide: commitName()

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { id: title; text: root.mode === "sleep" ? "Sleep timer" : "Zone settings"; font.pixelSize: Ui.fontSizeXXLarge }

        // --- settings -------------------------------------------------------------------------
        Flickable {
            id: settingsFlick
            visible: root.mode === "settings"
            width: parent.width
            height: Math.min(settingsSection.implicitHeight, root.bodyMax)
            contentHeight: settingsSection.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollBar.vertical: ScrollBar { policy: settingsFlick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            SmoothWheel {}
        Column {
            id: settingsSection
            width: settingsFlick.width - (settingsFlick.interactive ? Ui.spacingM : 0)
            spacing: Ui.spacingM
            StyledText { text: "Zone name"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            Rectangle {
                width: parent.width; height: 48
                radius: Theme.radius("xs")
                color: Theme.surfaceContainerHighest
                border.width: nameField.activeFocus ? 2 : 0
                border.color: Theme.primary
                // The whole field takes the click, not only the text.
                MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onClicked: nameField.forceActiveFocus() }
                TextInput {
                    id: nameField
                    anchors.fill: parent
                    anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true   // a long name scrolls inside the field
                    font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge
                    color: Theme.onSurface
                    selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                    selectedTextColor: Theme.onSurface
                    onTextEdited: root.nameEdited = true
                    onAccepted: root.commitName()
                }
            }
            // Zone icon (Roon: "Zone icon" / "Edit zone icon").
            Row {
                width: parent.width
                spacing: Ui.spacingM
                Rectangle {
                    width: 48; height: 48; radius: 24
                    color: Theme.secondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { anchors.centerIn: parent; name: root.iconSymbol(zoneIconKey); color: Theme.onSecondaryContainer }
                }
                Column {
                    width: parent.width - 48 - Ui.spacingM - iconBtn.width - Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: "Zone icon" }
                    StyledText { width: parent.width; text: zoneIconKey === "default" || zoneIconKey === "" ? "Default icon" : zoneIconKey; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                DButton { id: iconBtn; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "Edit zone icon"; onClicked: iconDialog.open() }
            }
            StyledText { text: "Zone options"; color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
            StyledText { text: "Crossfade time"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            // One button size (S) for every group in this dialog, as in the rest of the app.
            ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightS
                value: String(root.zs.crossfade || 0)
                options: [0, 2, 4, 6, 8, 10].map(s => ({ text: s === 0 ? "Off" : s + " s", value: String(s) }))
                onSelected: v => Roon.zoneSetting("crossfade", Number(v))
            }
            StyledText { text: "Volume leveling"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightS
                value: String(root.zs.leveling || 0)
                options: [{ text: "Off", value: "0" }, { text: "Track", value: "1" }, { text: "Album", value: "2" }, { text: "Auto", value: "3" }]
                onSelected: v => Roon.zoneSetting("leveling", Number(v))
            }
            // Each audio device of the zone: its auto standby, volume limits and Device Setup, all
            // through one setup transaction on the Core (DeviceSetupDialog).
            StyledText {
                visible: root.endpoints.length > 0
                text: root.endpoints.length > 1 ? "Audio devices in group" : "Audio device"
                color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS
            }
            Repeater {
                model: root.endpoints
                delegate: Rectangle {
                    id: devCard
                    required property var modelData
                    width: settingsSection.width
                    height: devCol.implicitHeight + Ui.spacingL * 2
                    radius: Theme.radius("l")
                    color: Theme.surfaceContainerHighest
                    Column {
                        id: devCol
                        anchors.fill: parent
                        anchors.margins: Ui.spacingL
                        spacing: Ui.spacingS
                        StyledText { width: parent.width; text: devCard.modelData.name; font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; visible: text !== ""; text: devCard.modelData.product && devCard.modelData.product.name ? devCard.modelData.product.name : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        StyledText { text: "DEVICE INFO"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingXS }
                        DeviceRow {
                            visible: !!devCard.modelData.supportsAutoSleep
                            title: "Auto standby"
                            detail: "Roon will automatically set your device to standby if you haven't played anything recently."
                            value: devCard.modelData.autoSleepEnabled ? "On" : "Never"
                            button: "Set auto standby"
                            onActivated: devSetup.begin("autoStandby", devCard.modelData.oid)
                        }
                        DeviceRow {
                            visible: !!devCard.modelData.supportsVolumeLimits
                            title: "Volume limits"
                            detail: "Set volume limits for safe and comfortable listening."
                            value: "Comfort " + root.limitText(devCard.modelData.volumeSoftLimit) + " · Safety " + root.limitText(devCard.modelData.volumeHardLimitMin) + " to " + root.limitText(devCard.modelData.volumeHardLimitMax)
                            button: "Set limits"
                            onActivated: devSetup.begin("volumeLimits", devCard.modelData.oid)
                        }
                        DeviceRow {
                            title: "Device Setup"
                            detail: devCard.modelData.product && devCard.modelData.product.name ? "" : "Unidentified device"
                            button: "Device Setup"
                            onActivated: devSetup.begin("device", devCard.modelData.oid)
                        }
                    }
                }
            }
        }
        }

        // --- sleep timer (Roon's 15 min / 30 / 45 / 1 hr / 2 hrs) -------------------------------
        Column {
            visible: root.mode === "sleep"
            width: parent.width
            spacing: Ui.spacingM
            StyledText {
                width: parent.width
                text: root.zs.sleepOn && root.zs.sleepUntil ? "Stops at " + Qt.formatTime(root.zs.sleepUntil, "HH:mm") + "." : "Playback stops after:"
                color: Theme.onSurfaceVariant
            }
            ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightS
                value: root.zs.sleepOn ? String(root.zs.sleepMinutes) : ""
                options: [15, 30, 45, 60, 120].map(m => ({ text: m < 60 ? m + " min" : (m / 60) + (m === 60 ? " hr" : " hrs"), value: String(m) }))
                onSelected: v => Roon.zoneSetting("sleep", Number(v))
            }
        }

        DeviceSetupDialog { id: devSetup }
        // Roon's "Zone icons" picker.
        DDialog {
            id: iconDialog
            heading: "Zone icons"
            dialogWidth: 460
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: root.zoneIcons
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool current: modelData[0] === root.zoneIconKey || (modelData[0] === "default" && root.zoneIconKey === "")
                        width: 64; height: 64; radius: Theme.radius("l")
                        color: current ? Theme.secondaryContainer : Theme.surfaceContainerHighest
                        StateLayer { hovered: im.containsMouse; pressed: im.pressed }
                        Column {
                            anchors.centerIn: parent
                            spacing: 2
                            DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: modelData[1]; color: current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                            StyledText { width: 60; horizontalAlignment: Text.AlignHCenter; text: modelData[0] === "default" ? "Default icon" : modelData[0]; font.pixelSize: 10; color: current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                        }
                        MouseArea { id: im; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Roon.muse("zoneIcon", { key: modelData[0] }); iconDialog.close(); } }
                    }
                }
            }
            buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: iconDialog.close() } ]
        }

        Row {
            id: buttons
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton {
                visible: root.mode === "sleep" && !!root.zs.sleepOn
                variant: "text"; text: "Turn off"
                onClicked: Roon.zoneSetting("sleep", 0)
            }
            DButton {
                variant: "text"; text: "Done"
                onClicked: root.close()   // aboutToHide commits the name
            }
        }
    }

}
