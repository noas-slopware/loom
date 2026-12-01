import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Setup: how this app looks and behaves on this device (Roon's per-client rows): Theme, Text size,
// Hide mouse pointer, Show hover tooltips, Roon Radio notifications and Clear image cache.
ColumnLayout {
    id: root
    spacing: 0

    FormCard.FormHeader { title: "Appearance" }
    FormCard.FormCard {
        // Roon's "Theme" (Light, Dark). Loom lists KDE color schemes (KColorSchemeManager), so dark mode works off
        // Plasma too; on Plasma "Default" follows the system's scheme. A scheme applies at once, no restart.
        FormCard.FormComboBoxDelegate {
            text: "Theme"
            model: ColorSchemes.schemes
            textRole: "name"
            valueRole: "id"
            currentIndex: Math.max(0, ColorSchemes.schemes.findIndex(s => s.id === ColorSchemes.activeId))
            onActivated: index => ColorSchemes.activate(ColorSchemes.schemes[index].id)
        }
        FormCard.FormDelegateSeparator {}
        // Roon's `user_font_scale_preference`: default, large, verylarge.
        FormCard.FormComboBoxDelegate {
            text: "Text size"
            readonly property var scales: [1.0, 1.15, 1.3]
            model: ["Default", "Large", "Very Large"]
            currentIndex: { let b = 0; for (let i = 0; i < scales.length; i++) if (Math.abs(scales[i] - ClientPrefs.textScale) < Math.abs(scales[b] - ClientPrefs.textScale)) b = i; return b; }
            onActivated: index => ClientPrefs.textScale = scales[index]
        }
        FormCard.FormDelegateSeparator { visible: !Kirigami.Settings.isMobile }
        FormCard.FormSwitchDelegate {
            id: hidePointer
            visible: !Kirigami.Settings.isMobile
            text: "Hide mouse pointer"
            description: "Be careful, you won't be able to see the mouse pointer after turning this on. This feature is meant for touchscreens."
            checked: ClientPrefs.hidePointer
            onToggled: {
                if (checked)
                    confirmHide.open();
                else
                    ClientPrefs.hidePointer = false;
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            text: "Show hover tooltips"
            description: "Hover your mouse over a control to see its label and keyboard shortcut."
            checked: ClientOptions.tooltips
            onToggled: ClientOptions.setTooltips(checked)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            text: "Enable Roon Radio notifications"
            description: "30 seconds before the next track starts, Roon Radio will let you know what's coming up."
            checked: Roon.prefs.radioNotifications !== false
            onToggled: Roon.setPref("radioNotifications", checked)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Clear image cache"
            description: "Erases Loom's cache on this device. This requires a restart to take effect."
            icon.name: "edit-clear-history"
            onClicked: clearCache.open()
        }
    }

    Kirigami.PromptDialog {
        id: confirmHide
        title: "Do you want to hide the mouse cursor?"
        subtitle: "This will hide the mouse cursor when using Loom. This is only recommended for touch screen devices."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: "Cancel"
                icon.name: "dialog-cancel"
                onTriggered: { confirmHide.close(); hidePointer.checked = Qt.binding(() => ClientPrefs.hidePointer); }
            },
            Kirigami.Action {
                text: "OK"
                icon.name: "dialog-ok"
                onTriggered: { confirmHide.close(); ClientPrefs.hidePointer = true; }
            }
        ]
        onClosed: hidePointer.checked = Qt.binding(() => ClientPrefs.hidePointer)
    }
    // Roon needs a restart to drop its cache. Loom empties the folder at once either way; Restart now also relaunches.
    SettingsRestartDialog {
        id: clearCache
        title: "Clear local cache"
        subtitle: "Loom must restart in order to clear the local cache."
        onRestartNow: ClientPrefs.clearImageCache()
        onRestartLater: ClientPrefs.clearImageCache()
    }
}
