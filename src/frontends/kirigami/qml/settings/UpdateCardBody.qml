import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// The rows of one update card of Roon's About tab (the Server's and each Roon Bridge's): the version line with the gear
// (popup_device_update) and the info button (popup_version_device_info), the status line in Roon's words, the progress, the
// links "Click here to install" and "Click here to relaunch" (hidden when updates are disabled by the Core) and "Check for
// updates". Put it inside a FormCard.
ColumnLayout {
    id: root
    property string title
    property string version
    // upToDate, checking, available, downloading, installing, pending, error (and the language* variants).
    property string status
    property var progress: null
    property bool disabled: false
    property bool waiting: false
    property bool installVisible: status === "available"
    property bool relaunchVisible: status === "pending"
    property bool canCheck: true
    property bool hasChangeLog: false
    property bool showGear: true
    readonly property bool busy: status === "downloading" || status === "installing" || status === "checking"
    signal installClicked
    signal relaunchClicked
    signal checkClicked
    signal changeLogClicked
    signal gearClicked
    signal infoClicked
    Layout.fillWidth: true
    spacing: 0

    function statusText() {
        if (root.waiting) return "Waiting for Roon Server...";
        const s = root.status.indexOf("language") === 0 ? "error" : root.status;
        switch (s) {
        case "upToDate": return "You have the latest version installed.";
        case "checking": return "Checking for an update...";
        case "available": return "An update is ready to be downloaded.";
        case "downloading": return "Downloading...";
        case "installing": return "Installing...";
        case "pending": return "An update is awaiting relaunch.";
        case "error": return "There was an error checking for an update.";
        }
        return "";
    }

    FormCard.FormTextDelegate {
        text: root.title
        description: root.version
        trailing: RowLayout {
            spacing: 0
            Controls.ToolButton {
                visible: root.showGear
                icon.name: "configure"
                text: "Update settings"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: root.gearClicked()
            }
            Controls.ToolButton {
                icon.name: "dialog-information"
                text: "Device info"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                onClicked: root.infoClicked()
            }
        }
    }
    FormCard.FormTextDelegate {
        visible: root.statusText() !== ""
        text: root.statusText()
        textItem.color: root.status === "error" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
        textItem.wrapMode: Text.Wrap
    }
    FormCard.AbstractFormDelegate {
        visible: root.busy
        hoverEnabled: false
        background: null
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            MeterBar {
                Layout.fillWidth: true
                from: 0; to: 100
                indeterminate: root.status === "checking" || root.progress === null || root.progress === undefined
                value: root.progress === null || root.progress === undefined ? 0 : root.progress
            }
            Controls.Label {
                visible: root.status !== "checking" && root.progress !== null && root.progress !== undefined
                text: Math.round(root.progress || 0) + "%"
                color: Kirigami.Theme.disabledTextColor
                font.features: { "tnum": 1 }
            }
        }
    }
    FormCard.FormButtonDelegate {
        visible: root.installVisible && !root.disabled
        text: "Click here to install"
        icon.name: "download"
        onClicked: root.installClicked()
    }
    FormCard.FormButtonDelegate {
        visible: root.relaunchVisible && !root.disabled
        text: "Click here to relaunch"
        icon.name: "system-reboot"
        onClicked: root.relaunchClicked()
    }
    FormCard.FormButtonDelegate {
        visible: !root.disabled && root.canCheck
        enabled: !root.busy
        text: "Check for updates"
        icon.name: "view-refresh"
        onClicked: root.checkClicked()
    }
    FormCard.FormButtonDelegate {
        visible: root.hasChangeLog
        text: "Read change log"
        icon.name: "view-list-text"
        onClicked: root.changeLogClicked()
    }
}
