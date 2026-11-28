import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Zone settings (name, crossfade, volume leveling) and Sleep timer, as one M3 basic
// dialog: surfaceContainerHigh, corner XL, headline + sections, text buttons at the end.
Popup {
    id: root
    property string mode: "settings"   // "settings" | "sleep"
    readonly property var zs: Roon.zoneSettings
    modal: true
    width: Math.min(480, parent ? parent.width - 48 : 480)
    // Centred as the (taller) settings dialog would be, in both modes: the title stays put
    // when the same dialog opens as Sleep timer.
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.max(Ui.spacingXL, Math.round((parent.height - (topPadding + bottomPadding + title.implicitHeight + settingsSection.implicitHeight + buttons.implicitHeight + Ui.spacingL * 3)) / 2)) : 0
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
        spacing: Ui.spacingL
        StyledText { id: title; text: root.mode === "sleep" ? "Sleep timer" : "Zone settings"; font.pixelSize: Ui.fontSizeXXLarge }

        // --- settings -------------------------------------------------------------------------
        Column {
            id: settingsSection
            visible: root.mode === "settings"
            width: parent.width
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
            StyledText { text: "Crossfade"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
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
