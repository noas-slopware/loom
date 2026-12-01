import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Roon ARC (read-only): the Core's status, why, Tailscale, the listening port and the
// server's addresses. Which status picks which sentence is Roon's own script, so the status and
// the reason are shown as the Core reports them.
ColumnLayout {
    id: root
    readonly property var ss: Roon.serverSettings || ({})
    readonly property var arc: ss.arc || ({})
    readonly property var server: ss.server || ({})
    spacing: 0
    Component.onCompleted: Roon.muse("coreLoad")

    function portText() {
        if (root.arc.port === null || root.arc.port === undefined) return "Automatic";
        return root.arc.port === 0 ? "Off" : String(root.arc.port);
    }
    function statusText() {
        const m = { Ready: "Ready", NotReady: "Not ready", AutomaticConfigFailed: "Automatic setup failed", ManualPortInUse: "The port is in use",
                    MultipleNatDetected: "More than one router found", NoInternet: "No internet" };
        return m[root.arc.status] || root.arc.status || "Unknown";
    }

    FormCard.FormHeader { title: "Roon ARC" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: !root.arc.supported
            text: "Roon ARC isn't available"
            description: "This server doesn't offer Roon ARC."
        }
        FormCard.FormSectionText { visible: !!root.arc.supported; text: "Download Roon ARC to connect Roon from outside your home." }
        FormCard.FormTextDelegate {
            visible: !!root.arc.supported
            text: root.arc.ready ? "Ready" : "Not ready"
            description: (root.arc.ready ? "Roon ARC can securely access your Roon Server." : "Roon ARC will not be able to access your Roon Server.")
                         + (root.arc.status && root.arc.status !== "Ready" && root.arc.status !== "NotReady" ? " (" + root.statusText() + ")" : "")
        }
        FormCard.FormDelegateSeparator { visible: !!root.arc.reason }
        FormCard.FormTextDelegate { visible: !!root.arc.reason; text: "Reason"; description: root.arc.reason || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.tailscaleText }
        FormCard.FormTextDelegate { visible: !!root.arc.tailscaleText; text: "Tailscale remote access"; description: root.arc.tailscaleText || "" }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: "Listening port"
            description: root.portText() + ". This is the local port your Roon Server listens on, for a secure connection between Roon ARC and your Roon Server."
        }
    }
    FormCard.FormHeader { title: "Roon Server information" }
    FormCard.FormCard {
        FormCard.FormTextDelegate { text: "Hostname"; description: root.server.name || root.server.coreName || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.mac }
        FormCard.FormTextDelegate { visible: !!root.arc.mac; text: "MAC Address"; description: root.arc.mac || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.externalIpv6 }
        FormCard.FormTextDelegate { visible: !!root.arc.externalIpv6; text: "IPv6 Address"; description: root.arc.externalIpv6 || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.localIp }
        FormCard.FormTextDelegate { visible: !!root.arc.localIp; text: "IPv4 Address"; description: root.arc.localIp || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.externalIp }
        FormCard.FormTextDelegate { visible: !!root.arc.externalIp; text: "External IP"; description: root.arc.externalIp || "" }
        FormCard.FormDelegateSeparator { visible: !!root.arc.upnp || !!root.arc.natPmp || !!root.arc.pcp }
        FormCard.FormTextDelegate {
            visible: !!root.arc.upnp || !!root.arc.natPmp || !!root.arc.pcp
            text: "Port mapping"
            description: [root.arc.upnp ? "UPnP" : "", root.arc.natPmp ? "NAT-PMP" : "", root.arc.pcp ? "PCP" : ""].filter(x => x !== "").join(" · ")
        }
    }
}
