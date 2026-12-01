import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > About > Roon Server: the update card of Roon's About tab. Version line, the status in
// Roon's words, "Check for updates", "Click here to install!" / "Click here to relaunch" and
// "Read change log". Prop `updates`; commands updatesCheck, updatesInstall, updatesRelaunch,
// updatesChangeLog. Roon has no confirm on the install link, so there is none here either.
ColumnLayout {
    id: root
    readonly property var up: Roon.updates || ({})
    readonly property string status: up.status || ""
    readonly property bool busy: status === "downloading" || status === "installing" || status === "checking"
    readonly property bool shown: !!up.supported
    visible: shown
    spacing: 0

    function statusText() {
        switch (root.status) {
        case "upToDate": return "You have the latest version installed.";
        case "checking": return "Checking for an update";
        case "available": return "An update is ready to be downloaded.";
        case "downloading": return "Downloading";
        case "installing": return "Installing";
        case "pending": return "An update is awaiting relaunch.";
        case "error": return "There was an error checking for an update.";
        }
        return "";
    }

    FormCard.FormHeader { title: "Roon Server" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: root.up.current ? "Version " + root.up.current : "Roon Server"
            description: root.statusText()
            descriptionItem.color: root.status === "error" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
        }
        FormCard.FormDelegateSeparator { visible: progressRow.visible }
        FormCard.AbstractFormDelegate {
            id: progressRow
            visible: root.busy
            background: null
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                MeterBar {
                    Layout.fillWidth: true
                    from: 0; to: 100
                    indeterminate: root.status === "checking" || root.up.progress === null || root.up.progress === undefined
                    value: root.up.progress === null || root.up.progress === undefined ? 0 : root.up.progress
                }
                Controls.Label {
                    visible: root.status !== "checking" && root.up.progress !== null && root.up.progress !== undefined
                    text: Math.round(root.up.progress || 0) + "%"
                    color: Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
            }
        }
        FormCard.FormDelegateSeparator { visible: installRow.visible }
        FormCard.FormButtonDelegate {
            id: installRow
            visible: root.status === "available" && !root.up.disabled
            text: "Click here to install!"
            description: root.up.available ? "Version " + root.up.available : ""
            icon.name: "download"
            onClicked: Roon.muse("updatesInstall")
        }
        FormCard.FormDelegateSeparator { visible: relaunchRow.visible }
        FormCard.FormButtonDelegate {
            id: relaunchRow
            visible: root.status === "pending" && !root.up.disabled
            text: "Click here to relaunch"
            icon.name: "system-reboot"
            onClicked: Roon.muse("updatesRelaunch")
        }
        FormCard.FormDelegateSeparator { visible: checkRow.visible }
        FormCard.FormButtonDelegate {
            id: checkRow
            visible: !root.up.disabled
            enabled: !root.busy
            text: "Check for updates"
            icon.name: "view-refresh"
            onClicked: Roon.muse("updatesCheck")
        }
        FormCard.FormDelegateSeparator { visible: logRow.visible }
        FormCard.FormButtonDelegate {
            id: logRow
            visible: !!root.up.hasChangeLog
            text: "Read change log"
            icon.name: "view-list-text"
            onClicked: { Roon.muse("updatesChangeLog"); changeLog.open(); }
        }
    }

    Kirigami.Dialog {
        id: changeLog
        title: "Change log"
        preferredWidth: Kirigami.Units.gridUnit * 30
        preferredHeight: Kirigami.Units.gridUnit * 28
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        Controls.ScrollView {
            implicitHeight: Kirigami.Units.gridUnit * 20
            Controls.Label {
                width: changeLog.availableWidth - Kirigami.Units.gridUnit * 2
                visible: !!root.up.changeLog
                wrapMode: Text.Wrap
                text: root.up.changeLog || ""
            }
            Controls.BusyIndicator {
                anchors.centerIn: parent
                running: visible
                visible: !root.up.changeLog
            }
        }
    }
}
