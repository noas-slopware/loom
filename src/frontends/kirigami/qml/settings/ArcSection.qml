import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Roon ARC, as Roon's pane: the intro with "Learn more" and the store buttons, the status block (dot, title,
// sub-line, the details when the status is not Ready), "Perform Connectivity Test", Tailscale, the diagnostics text with
// "Copy", and the expandable Listening port with "Reset" and "Show Advanced". serverSettings.arc has everything; the calls
// are arcTestConnectivity and arcSetPort {port}.
ColumnLayout {
    id: root
    readonly property var ss: Roon.serverSettings || ({})
    readonly property var arc: ss.arc || ({})
    readonly property var server: ss.server || ({})
    readonly property bool testing: !!arc.testing
    readonly property bool ready: arc.status === "Ready"
    property bool detailsOpen: true
    property bool portOpen: false
    property bool advancedOpen: false
    readonly property string statusTitle: testing ? "Testing..." : ready ? "Ready" : "Not ready"
    readonly property string statusLine: testing ? "Checking accessibility of Roon Server"
        : ready ? "Roon ARC can securely access your Roon Server" : "Roon ARC will not be able to access your Roon Server"
    readonly property string detailText: {
        if (ready)
            return "Your Roon Server was automatically configured and has been confirmed to be securely accessible by Roon ARC.";
        if (arc.status === "ManualPortInUse")
            return "Port " + arc.port + " is already in use. Either change the listening port or close any applications which may be using this port.";
        if (arc.status === "NoInternet")
            return "Unable to test Roon ARC access. Check your Internet connection";
        return "Roon ARC was unable to securely access your Roon Server";
    }
    // Roon shows the Tailscale block for its three problems, and when port forwarding is unconfirmed but Tailscale is fine.
    readonly property string tailscaleLine: arc.tailscaleText
        ? arc.tailscaleText
        : (arc.tailscale === "Ok" && !ready && !testing ? "Roon ARC could not confirm access through port forwarding, but Tailscale is connected and can provide remote access to this server." : "")
    spacing: 0
    Component.onCompleted: Roon.muse("coreLoad")

    // Screenshot and deep-link hook: "arcport" opens the Listening port area with the advanced information.
    function openDialog(which) {
        if (which === "arcport") { portOpen = true; advancedOpen = true; }
    }
    function dotColor() {
        return testing ? Kirigami.Theme.neutralTextColor : ready ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor;
    }

    ClipHelper { id: clip }

    FormCard.FormHeader { title: "Roon ARC" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: !root.arc.supported
            text: "Roon ARC isn't available"
            description: "This server doesn't offer Roon ARC."
        }
        FormCard.FormSectionText { visible: !!root.arc.supported; text: "Download Roon ARC to connect Roon from outside your home." }
        FormCard.FormLinkDelegate {
            visible: !!root.arc.supported
            text: "Learn more"
            url: "https://go.roonlabs.com/Roon/mobile_port_forwarding"
        }
        FormCard.FormLinkDelegate {
            visible: !!root.arc.supported
            text: "App Store"
            icon.name: "smartphone"
            url: "https://go.roonlabs.com/Roon/ARC_appstore"
        }
        FormCard.FormLinkDelegate {
            visible: !!root.arc.supported
            text: "Google Play"
            icon.name: "smartphone"
            url: "https://go.roonlabs.com/Roon/ARC_playstore"
        }
    }

    FormCard.FormCard {
        visible: !!root.arc.supported
        Layout.topMargin: Kirigami.Units.largeSpacing
        // The status block: dot, title and sub-line; the arrow toggles the details while the status is not Ready.
        FormCard.AbstractFormDelegate {
            id: statusRow
            text: root.statusTitle
            enabled: !root.ready
            onClicked: root.detailsOpen = !root.detailsOpen
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Rectangle {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 0.8
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: width / 2
                    color: root.dotColor()
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.statusTitle
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.textColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.statusLine
                        wrapMode: Text.Wrap
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                Controls.BusyIndicator {
                    visible: root.testing
                    running: visible
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Layout.preferredWidth
                }
                Kirigami.Icon {
                    visible: !root.ready && !root.testing
                    source: root.detailsOpen ? "arrow-up" : "arrow-down"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Layout.preferredWidth
                }
            }
        }
        FormCard.FormTextDelegate {
            visible: root.ready || (!root.ready && root.detailsOpen && !root.testing)
            text: root.detailText
            textItem.wrapMode: Text.Wrap
        }
        FormCard.FormTextDelegate {
            visible: !root.ready && root.detailsOpen && !root.testing
            text: "Please ensure UPnP is enabled on all routers so Roon can automatically configure your network for ARC"
            textItem.wrapMode: Text.Wrap
        }
        FormCard.FormLinkDelegate {
            visible: !root.ready && root.detailsOpen && !root.testing
            text: "Start troubleshooting"
            url: "https://go.roonlabs.com/Roon/mobile_port_troubleshooting"
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Perform Connectivity Test"
            icon.name: "view-refresh"
            enabled: !root.testing
            onClicked: Roon.muse("arcTestConnectivity")
        }
    }

    FormCard.FormHeader { title: "Tailscale remote access"; visible: !!root.arc.supported && root.tailscaleLine !== "" }
    FormCard.FormCard {
        visible: !!root.arc.supported && root.tailscaleLine !== ""
        FormCard.FormTextDelegate { text: root.tailscaleLine; textItem.wrapMode: Text.Wrap }
    }

    FormCard.FormHeader { title: "Diagnostics data for Roon Support"; visible: !!root.arc.supported && !root.ready && !!root.arc.reason }
    FormCard.FormCard {
        visible: !!root.arc.supported && !root.ready && !!root.arc.reason
        FormCard.AbstractFormDelegate {
            hoverEnabled: false
            background: null
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.arc.reason || ""
                    wrapMode: Text.WrapAnywhere
                    font.family: "monospace"
                    font.pointSize: Math.max(7, Kirigami.Theme.defaultFont.pointSize - 1)
                    color: Kirigami.Theme.textColor
                }
                Controls.Button {
                    text: "Copy"
                    icon.name: "edit-copy"
                    flat: true
                    onClicked: clip.copyText(root.arc.reason || "", "Diagnostics data")
                }
            }
        }
    }

    FormCard.FormCard {
        visible: !!root.arc.supported
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormButtonDelegate {
            text: "Listening port"
            description: "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server."
            onClicked: root.portOpen = !root.portOpen
        }
        FormCard.FormLinkDelegate {
            visible: root.portOpen
            text: "More info"
            url: "https://go.roonlabs.com/Roon/mobile_port_troubleshooting"
        }
        FormCard.FormTextDelegate {
            visible: root.portOpen
            text: "Roon Server IP"
            description: root.arc.localIp || root.server.ipAddress || ""
        }
        FormCard.FormTextFieldDelegate {
            id: portField
            visible: root.portOpen
            label: "Port"
            text: root.arc.port === null || root.arc.port === undefined ? "" : String(root.arc.port)
            placeholderText: "Automatic"
            inputMethodHints: Qt.ImhDigitsOnly
            status: root.arc.status === "ManualPortInUse" ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            statusMessage: root.arc.status === "ManualPortInUse" ? "Port " + root.arc.port + " is already in use." : ""
            onAccepted: Roon.muse("arcSetPort", { port: text.trim() === "" ? null : text.trim() })
        }
        FormCard.FormButtonDelegate {
            visible: root.portOpen
            text: "Reset"
            icon.name: "edit-undo"
            onClicked: Roon.muse("arcSetPort", { port: null })
        }
        FormCard.FormButtonDelegate {
            visible: root.portOpen
            text: root.advancedOpen ? "Hide Advanced" : "Show Advanced"
            icon.name: root.advancedOpen ? "arrow-up" : "arrow-down"
            onClicked: root.advancedOpen = !root.advancedOpen
        }
    }

    FormCard.FormHeader { title: "Roon Server information"; visible: !!root.arc.supported && root.portOpen && root.advancedOpen }
    FormCard.FormCard {
        visible: !!root.arc.supported && root.portOpen && root.advancedOpen
        Repeater {
            model: [
                { label: "Hostname", value: root.server.name || root.server.coreName || "" },
                { label: "MAC Address", value: root.arc.mac || "" },
                { label: "IPv6 Address", value: root.arc.externalIpv6 || "" },
                { label: "IPv4 Address", value: root.arc.localIp || root.arc.externalIp || "" }
            ]
            delegate: ColumnLayout {
                id: info
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: info.index > 0 }
                FormCard.FormTextDelegate {
                    text: info.modelData.label
                    description: info.modelData.value
                    trailing: RowLayout {
                        Controls.ToolButton {
                            icon.name: "edit-copy"
                        text: "Copy"
                        display: Controls.AbstractButton.IconOnly
                        enabled: info.modelData.value !== ""
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: "Copy"
                            onClicked: clip.copyText(info.modelData.value, info.modelData.label)
                        }
                    }
                }
            }
        }
    }
}
