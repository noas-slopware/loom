import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's connection and startup windows (login.broo:1226-2062, ui.broo:1460-1510) as one full-window layer:
//   choose    win_choosebroker: "Connect to your Roon Server", a card per Core found (Roon.cores), or "Looking for your
//             Roon Server" while none answers, "Are you new to Roon?", "Configure Roon OS devices".
//   waiting   win_disconnected_broker's default block (and win_localserver_disconnected): "Waiting for your Roon Server".
//   mismatch  win_disconnected_broker's version blocks from coreVersionMismatch (SH-75).
//   lost      resuming_connection: the window dims under a bar "Waiting for your Roon Server" after a working link drops.
//   library   win_apploading, win_database_is_corrupt, win_database_storage_unavailable from libraryStatus.
// Mock runs never show it unless a screenshot asks (shot = one of the names, "library:<state>").
Controls.Popup {
    id: scr
    property var window: null
    property string shot: ""
    property bool wasConnected: false
    property bool chooseAsked: false       // "Select a different Roon Server"
    property bool startupLate: false       // 4 s without a Core at start (Main's old fallback delay)
    property bool lostLate: false          // the resume timeout (connection.resume_timeout): "Uh oh, something's not right"
    property bool helpOpen: false

    readonly property bool connected: Roon.internalLink === "connected"
    readonly property var mm: Roon.coreVersionMismatch || ({})
    readonly property var lib: Roon.libraryStatus || ({})
    readonly property var badLib: ["upgrading", "cleaning", "failed", "incompatible", "cannotOpen", "corrupt", "storageUnavailable"]
    readonly property string screen: {
        if (shot !== "")
            return shot.split(/[:-]/)[0];
        if (Roon.mock)
            return "";
        if (mm.active)
            return "mismatch";
        if (connected)
            return badLib.indexOf(lib.state) >= 0 ? "library" : "";
        if (chooseAsked)
            return "choose";
        if (wasConnected)
            return "lost";
        if (!startupLate)
            return "";
        return (Roon.coreId || "") === "" ? "choose" : "waiting";
    }
    readonly property string libState: shot.indexOf("library") === 0 ? shot.substring(8) : (lib.state || "")
    readonly property string device: "PC"

    onConnectedChanged: {
        if (connected) {
            wasConnected = true;
            chooseAsked = false;
            lostLate = false;
            lostTimer.stop();
        } else if (wasConnected) {
            lostTimer.restart();
        }
    }
    Timer { interval: 4000; running: !scr.connected && !scr.startupLate && !scr.wasConnected; onTriggered: scr.startupLate = true }
    Timer { id: lostTimer; interval: 30000; onTriggered: scr.lostLate = true }
    // Roon asks the refused Core for its update state when the window shows (and on "Retry now").
    onScreenChanged: if (screen === "mismatch" && !Roon.mock) Roon.muse("coreVersionCheck")

    parent: Controls.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: screen !== ""
    modal: true
    // The lost-connection layer dims the window under its bar (resuming_connection); the full screens are opaque.
    dim: screen === "lost"
    closePolicy: Controls.Popup.NoAutoClose
    padding: 0
    background: Rectangle {
        color: scr.screen === "lost" ? "transparent" : Kirigami.Theme.backgroundColor
    }

    function link(url) { Qt.openUrlExternally(url); }

    contentItem: Item {
        // Top right: Roon's "Toggle fullscreen mode" on the connection windows.
        Controls.ToolButton {
            visible: scr.screen === "choose" || scr.screen === "waiting" || scr.screen === "mismatch"
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: Kirigami.Units.smallSpacing
            z: 2
            icon.name: "view-fullscreen"
            text: "Toggle fullscreen mode"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: scr.window.toggleFullScreen()
        }
        Loader {
            anchors.fill: parent
            sourceComponent: scr.screen === "choose" ? chooseC : scr.screen === "waiting" ? waitingC : scr.screen === "mismatch" ? mismatchC
                           : scr.screen === "lost" ? lostC : scr.screen === "library" ? libraryC : null
        }
    }

    // A centred column that scrolls on short windows.
    component Page: Controls.ScrollView {
        id: pg
        default property alias content: col.data
        implicitWidth: Kirigami.Units.gridUnit * 20
        implicitHeight: Kirigami.Units.gridUnit * 20
        contentWidth: availableWidth
        ColumnLayout {
            id: col
            width: Math.min(pg.availableWidth - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 30)
            x: (pg.availableWidth - width) / 2
            spacing: Kirigami.Units.largeSpacing
            Item { Layout.preferredHeight: Kirigami.Units.gridUnit * 2 }
        }
    }
    component Para: Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
    component Dots: Controls.Label {
        property int n: 0
        text: ".".repeat(n)
        Layout.preferredWidth: Kirigami.Units.gridUnit
        Timer { interval: 500; running: scr.visible; repeat: true; onTriggered: parent.n = (parent.n + 1) % 4 }
    }
    // The phone-only "Hitting the road?" block (Roon ARC).
    component ArcBlock: ColumnLayout {
        visible: !!scr.window && scr.window.compact
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { Layout.fillWidth: true; level: 3; text: "Hitting the road?"; horizontalAlignment: Text.AlignHCenter }
        Para { text: "Download Roon ARC to access your library from anywhere." }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Controls.Button { text: "App Store"; icon.name: "internet-services"; onClicked: scr.link("https://go.roonlabs.com/Roon/ARC_appstore") }
            Controls.Button { text: "Google Play"; icon.name: "internet-services"; onClicked: scr.link("https://go.roonlabs.com/Roon/ARC_playstore") }
        }
    }

    Component {
        id: chooseC
        Page {
            Kirigami.Heading { Layout.fillWidth: true; level: 1; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "Connect to your Roon Server" }
            Para { text: "The Roon Server is the brain of your Roon system. It manages your Audio devices, music library, and any Roon Remotes on your network." }
            Repeater {
                model: Roon.cores || []
                delegate: Kirigami.AbstractCard {
                    id: card
                    required property var modelData
                    readonly property bool current: modelData.id === Roon.coreId
                    Layout.fillWidth: true
                    showClickFeedback: true
                    onClicked: { scr.chooseAsked = false; Roon.chooseCore(modelData.id); }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.large
                            Layout.preferredHeight: Kirigami.Units.iconSizes.large
                            source: "network-server"
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Kirigami.Heading { Layout.fillWidth: true; level: 3; text: card.modelData.name || ""; elide: Text.ElideRight }
                            Controls.Label { Layout.fillWidth: true; visible: !!card.modelData.version; text: "Version " + card.modelData.version; elide: Text.ElideRight }
                            Controls.Label { Layout.fillWidth: true; visible: !!card.modelData.host; text: "/" + card.modelData.host; color: Kirigami.Theme.disabledTextColor }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: !card.current ? "Ready" : scr.connected ? "Ready" : Roon.internalLink === "connecting" ? "Connecting..." : "Connection failed"
                                color: card.current && !scr.connected && Roon.internalLink !== "connecting" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.positiveTextColor
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                visible: (Roon.cores || []).length === 0
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Heading { Layout.fillWidth: true; level: 2; horizontalAlignment: Text.AlignHCenter; text: "Looking for your Roon Server" }
                Para { text: "Roon Server is required to proceed. Make sure your Roon Server is powered on and connected to your network." }
                Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: scr.visible }
                Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Need help finding your Roon Server?"; onClicked: needHelp.open() }
            }
            Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Find my Roon OS device (Nucleus, ROCK, etc.)"; onClicked: roonOs.openScan() }
            Kirigami.AbstractCard {
                Layout.fillWidth: true
                showClickFeedback: true
                onClicked: scr.link("https://go.roonlabs.com/Roon/onboarding_new_user")
                contentItem: ColumnLayout {
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; text: "Are you new to Roon?" }
                    Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Set up your Roon Server to get started" }
                }
            }
            Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Configure Roon OS devices"; onClicked: roonOs.openScan() }
        }
    }

    Component {
        id: waitingC
        Page {
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Kirigami.Heading { level: 1; text: "Waiting for your Roon Server" }
                Dots { font.pixelSize: Kirigami.Theme.defaultFont.pixelSize * 1.6 }
            }
            Para {
                text: Roon.internalLink === "connecting"
                      ? "Roon is still trying to connect, but it's taking longer than normal."
                      : "Your Roon Server doesn't seem to be running."
            }
            Para { text: "Check that your Roon Server is on and connected. You may also want to confirm your network settings and firewall." }
            Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Need help?"; onClicked: scr.helpOpen = !scr.helpOpen }
            ColumnLayout {
                visible: scr.helpOpen
                Layout.fillWidth: true
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Please check that:" }
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "• This " + scr.device + " is connected to your network." }
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "• The other device is powered on and connected to your network." }
                Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "• Roon Server is running on the other device." }
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    text: "• Roon on the other device is configured to accept <a href=\"http://go.roonlabs.com/Roon/configureserver\">Remote connections</a>"
                    onLinkActivated: link => scr.link(link)
                }
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    text: "For more help, check our <a href=\"http://go.roonlabs.com/Roon/supportforums\">Support Page</a>"
                    onLinkActivated: link => scr.link(link)
                }
            }
            Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Select a different Roon Server"; onClicked: scr.chooseAsked = true }
            ArcBlock {}
        }
    }

    Component {
        id: mismatchC
        Page {
            id: mp
            readonly property var su: scr.mm.serverUpdates || ({})
            readonly property string s: scr.mm.screen || "softwareUpdateNeeded"
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: mp.s === "incompatibleVersions" ? "Incompatible versions" : mp.s === "legacy" ? "One of your devices is running Roon Legacy"
                    : mp.s === "upgrade" ? "Time for an upgrade" : "Software update needed"
            }
            Para {
                visible: text !== ""
                text: mp.s === "incompatibleVersions" ? "Roon is trying to connect but your Roon Server and Roon Remote are running different versions."
                    : mp.s === "upgrade" ? (scr.mm.coreNotCompatible ? "This device does not support Roon 2.0" : "Install a new version of Roon to continue.")
                    : mp.s === "legacy" ? "" : "Roon is trying to connect, but it looks like one or more devices on your network need a software update."
            }
            Kirigami.LinkButton {
                visible: mp.s === "incompatibleVersions"
                Layout.alignment: Qt.AlignHCenter
                text: "More info"
                onClicked: scr.link("https://go.roonlabs.com/Roon/incompatible_versions")
            }
            // The two devices: the Core and this one.
            Repeater {
                model: [
                    { name: scr.mm.coreName || Roon.coreName || "Roon Server", branch: scr.mm.serverBranchLabel || "", version: mp.su.currentVersion ? mp.su.currentVersion.displayValue || "" : "", server: true },
                    { name: "This " + scr.device, branch: scr.mm.localBranchLabel || "", version: Qt.application.version, server: false }
                ]
                delegate: Kirigami.AbstractCard {
                    id: dev
                    required property var modelData
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.large
                            Layout.preferredHeight: Kirigami.Units.iconSizes.large
                            source: dev.modelData.server ? "network-server" : "computer"
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Kirigami.Heading { Layout.fillWidth: true; level: 3; text: dev.modelData.name; elide: Text.ElideRight }
                            Controls.Label { Layout.fillWidth: true; visible: dev.modelData.branch !== ""; text: dev.modelData.branch }
                            Controls.Label { Layout.fillWidth: true; visible: dev.modelData.version !== ""; text: dev.modelData.version; color: Kirigami.Theme.disabledTextColor }
                        }
                        Controls.Button {
                            visible: dev.modelData.server && !!scr.mm.updateNowVisible
                            text: mp.su.status === "pending" ? "Relaunch" : "Update now"
                            onClicked: Roon.muse("coreVersionUpdate")
                        }
                        Controls.Button {
                            visible: dev.modelData.server && !!scr.mm.retryNowVisible
                            text: "Check for an update"
                            onClicked: Roon.muse("coreVersionCheck")
                        }
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.StyledText
                text: "In order to connect, first click \"Update now\" above. For more information about resolving mismatched versions visit our <a href=\""
                      + (scr.mm.roon2AndLegacy ? "https://go.roonlabs.com/Roon/roon2_legacy_versions" : scr.mm.coreNotCompatible ? "https://go.roonlabs.com/Roon/roon2_incompatible" : "https://go.roonlabs.com/Roon/incompatible_versions")
                      + "\">Help Center</a>."
                onLinkActivated: link => scr.link(link)
            }
            Kirigami.LinkButton { Layout.alignment: Qt.AlignHCenter; text: "Select a different Roon Server"; onClicked: scr.chooseAsked = true }
            ArcBlock {}
        }
    }

    Component {
        id: lostC
        Item {
            // Roon's resuming_connection_row: the bar at the bottom of the dimmed window.
            Kirigami.ShadowedRectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Kirigami.Units.gridUnit * 2
                width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, lostCol.implicitWidth + Kirigami.Units.gridUnit * 2)
                height: lostCol.implicitHeight + Kirigami.Units.largeSpacing * 2
                radius: Kirigami.Units.cornerRadius
                color: Kirigami.Theme.backgroundColor
                ColumnLayout {
                    id: lostCol
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    spacing: Kirigami.Units.smallSpacing
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.BusyIndicator { visible: !scr.lostLate; running: visible; Layout.preferredHeight: Kirigami.Units.iconSizes.medium; Layout.preferredWidth: Layout.preferredHeight }
                        Kirigami.Heading { Layout.fillWidth: true; level: 3; text: scr.lostLate ? "Uh oh, something’s not right" : "Waiting for your Roon Server" }
                        Controls.ToolButton {
                            icon.name: "help-contextual"
                            text: "Help"
                            display: Controls.AbstractButton.IconOnly
                            checkable: true
                            checked: scr.helpOpen
                            onClicked: scr.helpOpen = !scr.helpOpen
                        }
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                        visible: scr.helpOpen && !scr.lostLate
                        wrapMode: Text.Wrap
                        text: "Roon will resume automatically as soon as your Roon Server is available."
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                        visible: scr.lostLate
                        wrapMode: Text.Wrap
                        text: "Make sure your Roon Server is turned on and that you’re connected to the same network."
                    }
                    Kirigami.LinkButton { visible: scr.lostLate; text: "Select a different Roon Server"; onClicked: scr.chooseAsked = true }
                }
            }
        }
    }

    Component {
        id: libraryC
        Page {
            id: lp
            readonly property string st: scr.libState
            readonly property bool busy: st === "upgrading" || st === "cleaning" || st === "loading"
            Kirigami.Icon {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Kirigami.Units.iconSizes.enormous
                Layout.preferredHeight: Kirigami.Units.iconSizes.enormous
                source: lp.busy ? "view-refresh" : "computer-fail"
                fallback: "dialog-error"
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: text !== ""
                text: scr.lib.title || ""
            }
            Repeater {
                model: scr.lib.lines || []
                delegate: Para { required property var modelData; text: modelData }
            }
            Controls.BusyIndicator { visible: lp.busy; running: visible; Layout.alignment: Qt.AlignHCenter }
            Kirigami.LinkButton {
                visible: !!scr.lib.helpUrl
                Layout.alignment: Qt.AlignHCenter
                text: scr.lib.helpUrl && scr.lib.helpUrl.indexOf("supportissue") >= 0 ? "Community site" : "Help Center"
                onClicked: scr.link(scr.lib.helpUrl)
            }
            Controls.Button {
                visible: lp.st === "corrupt"
                Layout.alignment: Qt.AlignHCenter
                text: "Restore a backup"
                icon.name: "document-revert"
                onClicked: { scr.shot = ""; scr.window.go("settings", { section: "backups" }); }
            }
            Kirigami.LinkButton {
                visible: !lp.busy
                Layout.alignment: Qt.AlignHCenter
                text: scr.lib.switchCoreLabel || "Select a different Roon Server"
                onClicked: scr.chooseAsked = true
            }
        }
    }

    NeedHelpDialog { id: needHelp; parent: Controls.Overlay.overlay }
    RoonOsDialog { id: roonOs; parent: Controls.Overlay.overlay }
}
