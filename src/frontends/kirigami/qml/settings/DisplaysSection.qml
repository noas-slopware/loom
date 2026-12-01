import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's Displays (Settings > Displays and the volume popup's Displays dialog): each display shows the
// selected zone's Now Playing. Per display: "Display on" (Display now / Stop display), "Start on
// playback" or "Don't start on playback" for this zone, enabled and lyrics toggles where the display
// has them, and Rename display. Roon.displays rows: { oid, name, type (Roon's name for it), typeRaw, enabled, active, automatic,
// supportsEnabled, supportsLyrics, lyrics }; every change comes back as the same prop.
ColumnLayout {
    id: root
    readonly property var list: Roon.displays || []
    spacing: 0

    function statusText(d) {
        const where = d.type || "Display";   // Roon's own name: Chromecast, RoonOS, Web display
        if (d.supportsEnabled && !d.enabled)
            return where + " · Disabled";
        return where + (d.active ? " · Showing " + (Roon.currentZone.name || "this zone") : d.automatic ? " · Starts on playback" : "");
    }

    FormCard.FormHeader { title: "Displays" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.list.length === 0
            text: "No available displays"
            description: "Open the Web display address below in a browser, or enable a Chromecast in Roon."
        }
        FormCard.FormTextDelegate {
            visible: root.list.length > 0 && !!Roon.currentZone.name
            text: "Zone: " + (Roon.currentZone.name || "")
            description: "Each display below shows this zone's Now Playing."
        }
    }

    Repeater {
        model: root.list
        delegate: ColumnLayout {
            id: card
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            FormCard.FormHeader { title: card.modelData.name || "Display" }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: root.statusText(card.modelData)
                    icon.name: card.modelData.type === "Chromecast" ? "video-television" : card.modelData.type === "Web display" ? "internet-web-browser" : "video-display"
                }
                FormCard.FormSwitchDelegate {
                    text: "Display on"
                    description: checked ? "Stop display" : "Display now"
                    enabled: !card.modelData.supportsEnabled || card.modelData.enabled
                    checked: !!card.modelData.active
                    onToggled: Roon.setDisplayMode(card.modelData.oid, checked ? "now" : "stop")
                }
                FormCard.FormComboBoxDelegate {
                    text: "When this zone plays"
                    model: ["Start on playback", "Don't start on playback"]
                    currentIndex: card.modelData.automatic ? 0 : 1
                    onActivated: idx => Roon.setDisplayMode(card.modelData.oid, idx === 0 ? "start" : "manual")
                }
                FormCard.FormSwitchDelegate {
                    visible: !!card.modelData.supportsEnabled
                    text: "Enabled"
                    checked: !!card.modelData.enabled
                    onToggled: Roon.setDisplayEnabled(card.modelData.oid, checked)
                }
                FormCard.FormSwitchDelegate {
                    visible: !!card.modelData.supportsLyrics
                    text: "Show lyrics"
                    checked: !!card.modelData.lyrics
                    onToggled: Roon.setDisplayLyrics(card.modelData.oid, checked)
                }
                FormCard.FormButtonDelegate {
                    text: "Rename display"
                    icon.name: "edit-rename"
                    onClicked: { renameDialog.oid = card.modelData.oid; renameField.text = card.modelData.name || ""; renameDialog.open(); }
                }
            }
        }
    }

    FormCard.FormHeader { visible: Roon.webDisplayUrl !== ""; title: "Web display" }
    FormCard.FormCard {
        visible: Roon.webDisplayUrl !== ""
        FormCard.FormTextDelegate { text: Roon.webDisplayUrl; description: "Open this address in a browser to use it as a display." }
        FormCard.FormButtonDelegate { text: "Open"; icon.name: "document-open-remote"; onClicked: Qt.openUrlExternally(Roon.webDisplayUrl) }
    }

    SheetDialog {
        id: renameDialog
        property string oid
        title: "Rename display"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function save() {
            const n = renameField.text.trim();
            if (n !== "")
                Roon.renameDisplay(oid, n);
            close();
        }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: renameDialog.close() },
            Kirigami.Action { text: "Save"; icon.name: "dialog-ok"; enabled: renameField.text.trim() !== ""; onTriggered: renameDialog.save() }
        ]
        onOpened: { renameField.forceActiveFocus(); renameField.selectAll(); }
        ColumnLayout {
            Controls.Label { text: "Display name"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.TextField { id: renameField; Layout.fillWidth: true; onAccepted: renameDialog.save() }
        }
    }
}
