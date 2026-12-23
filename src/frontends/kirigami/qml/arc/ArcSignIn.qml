import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import LoomKirigami

// ARC's first run as one full-window layer: sign in with the Roon account (the browser does it, arcd gets the answer), choose a
// Roon Server, choose a profile. Before the first sign-in arcd downloads the app's keys from Roon's own ARC app, with its
// progress here. Also what shows while there is no arcd to talk to, or the other mode's daemon answered.
Controls.Popup {
    id: scr
    property var window: null
    property string shot: ""             // screenshot runs: a step's name
    property bool daemonLate: false      // arcd starts in a moment: no message about it before 4 s are over
    property bool profileAsked: false    // a server was picked here: who listens is asked once

    readonly property var session: ArcApi.session
    readonly property string state_: session.state || ""
    readonly property var keys: ArcApi.constants
    readonly property bool keysFromConfig: keys.source === "config"   // a file named in arcd.conf: only the config can fix it
    readonly property bool keysPending: state_ !== "" && session.canLogin === false
    readonly property bool hasCore: (Roon.coreId || "") !== ""
    readonly property string step: {
        if (shot !== "")
            return shot;
        if (!Roon.arcMode || Roon.mock)
            return "";
        if (Roon.wrongDaemon !== "")
            return "wrong";
        if (state_ === "")
            return daemonLate ? "daemon" : "";
        if (state_ !== "loggedIn")
            return "login";
        if (!hasCore)            // the props come one by one at start: no question while the saved server is on its way
            return ["idle", "unreachable", "error"].indexOf(ArcApi.connection.state) >= 0 ? "core" : "";
        return profileAsked && (Roon.profiles || []).length > 1 ? "profile" : "";
    }
    Timer { interval: 4000; running: Roon.arcMode && scr.state_ === "" && !scr.daemonLate; onTriggered: scr.daemonLate = true }

    parent: Controls.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: step !== ""
    modal: true
    dim: false
    padding: 0
    closePolicy: Controls.Popup.NoAutoClose
    background: Rectangle { color: Kirigami.Theme.backgroundColor }

    component Para: Controls.Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }
    component Title: Kirigami.Heading {
        Layout.fillWidth: true
        level: 1
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }

    contentItem: Controls.ScrollView {
        id: scroll
        contentWidth: availableWidth
        Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 0
            Item { Layout.preferredHeight: Math.max(Kirigami.Units.gridUnit * 2, (scroll.availableHeight - body.implicitHeight) / 2) }
            ColumnLayout {
                id: body
                Layout.alignment: Qt.AlignHCenter
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 26
                Layout.leftMargin: Kirigami.Units.gridUnit
                Layout.rightMargin: Kirigami.Units.gridUnit
                spacing: Kirigami.Units.largeSpacing * 2

                // ---- no arcd, or not arcd
                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    visible: scr.step === "daemon" || scr.step === "wrong"
                    icon.name: "network-disconnect"
                    text: scr.step === "wrong" ? "This isn't arcd" : "Loom ARC can't reach arcd"
                    explanation: scr.step === "wrong" ? Roon.wrongDaemon : "arcd is the part of Loom ARC that talks to Roon and plays the music. Check that it's installed, then open Loom ARC again."
                }

                // ---- sign-in
                Kirigami.Icon {
                    visible: scr.step === "login"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Kirigami.Units.iconSizes.enormous
                    Layout.preferredHeight: Kirigami.Units.iconSizes.enormous
                    source: "audio-headphones-symbolic"
                }
                Title { visible: scr.step === "login"; text: "Sign in to your Roon account" }
                Para {
                    visible: scr.step === "login" && scr.state_ === "loggedOut" && !scr.keysPending
                    text: "Loom ARC plays your Roon library on this device, at home or away. It needs a Roon Server that's set up for Roon ARC."
                }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: scr.step === "login" && !!scr.session.error && !!scr.session.canLogin
                    type: Kirigami.MessageType.Error
                    text: String(scr.session.error || "")
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: scr.step === "login" && scr.keysPending && !scr.keysFromConfig && scr.keys.state !== "error" && scr.keys.state !== "cancelled"
                    spacing: Kirigami.Units.smallSpacing
                    Para { text: "Getting Loom ARC ready…"; font.weight: Font.DemiBold }
                    Loader {   // only while it shows: a hidden Breeze ProgressBar keeps working
                        Layout.fillWidth: true
                        active: parent.visible
                        sourceComponent: Controls.ProgressBar {
                            from: 0
                            to: Math.max(1, scr.keys.total || 0)
                            value: scr.keys.received || 0
                        }
                    }
                    Para {
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        text: "Downloading the Roon ARC app's keys" + (scr.keys.total ? ": " + mb(scr.keys.received) + " of " + mb(scr.keys.total) + " MB" : "")
                        function mb(n) { return (Number(n || 0) / 1e6).toFixed(1); }
                    }
                    Controls.Button {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Cancel"
                        icon.name: "dialog-cancel"
                        onClicked: ArcApi.call("cancelConstants")
                    }
                }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: scr.step === "login" && scr.keysPending && scr.keysFromConfig
                    type: Kirigami.MessageType.Error
                    text: "arcd can't sign in: " + (scr.keys.error || scr.session.constantsError || "the constants file in arcd.conf doesn't load") + "."
                }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: scr.step === "login" && scr.keysPending && !scr.keysFromConfig && (scr.keys.state === "error" || scr.keys.state === "cancelled")
                    type: scr.keys.state === "error" ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
                    text: scr.keys.state === "error"
                          ? "Couldn't download the Roon ARC app's keys: " + (scr.keys.error || "") + ". Try again, or choose a constants file you have."
                          : "Download cancelled. Loom ARC needs the Roon ARC app's keys to sign in."
                    actions: [
                        Kirigami.Action { text: "Try again"; icon.name: "view-refresh"; onTriggered: ArcApi.call("fetchConstants") },
                        Kirigami.Action { text: "Choose file…"; icon.name: "document-open"; onTriggered: keysFile.open() }
                    ]
                }
                Controls.Button {
                    visible: scr.step === "login" && scr.state_ === "loggedOut" && !!scr.session.canLogin
                    Layout.alignment: Qt.AlignHCenter
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 10
                    text: "Sign in"
                    icon.name: "im-user-online"
                    highlighted: true
                    onClicked: ArcApi.login()
                }
                ColumnLayout {
                    visible: scr.step === "login" && (scr.state_ === "loggingIn" || scr.state_ === "awaitingBrowser")
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Controls.BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        visible: scr.state_ === "loggingIn"
                        running: visible && scr.opened
                    }
                    Para {
                        text: scr.state_ !== "loggingIn" ? "Finish signing in in your browser. Loom ARC continues by itself."
                            : scr.keys.state === "resolving" ? "Signing in and checking the app's keys with Roon…" : "Signing in…"
                    }
                    Para {
                        visible: loginAddress.visible
                        text: "If the browser didn't open, open this address:"
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                    Controls.TextArea {
                        id: loginAddress
                        visible: scr.state_ === "awaitingBrowser" && ArcApi.loginUrl !== ""
                        Layout.fillWidth: true
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: ArcApi.loginUrl
                        font: Ui.smallFont
                    }
                    RowLayout {
                        visible: loginAddress.visible
                        Layout.alignment: Qt.AlignHCenter
                        Controls.Button { text: "Open browser"; icon.name: "internet-web-browser"; onClicked: Qt.openUrlExternally(ArcApi.loginUrl) }
                        Controls.Button { text: "Start over"; icon.name: "view-refresh"; onClicked: ArcApi.login() }
                    }
                }

                // ---- the account's Roon Servers
                Title { visible: scr.step === "core"; text: "Choose your Roon Server" }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: scr.step === "core" && !!ArcApi.connection.error && ArcApi.connection.state !== "connecting"
                    type: Kirigami.MessageType.Error
                    text: "Couldn't connect to your Roon Server: " + (ArcApi.connection.error || "") + "."
                }
                Repeater {
                    model: scr.step === "core" ? ArcApi.cores : []
                    delegate: Kirigami.AbstractCard {
                        id: card
                        required property var modelData
                        readonly property bool ok: modelData.accessStatus === "ok" && modelData.loadStatus === "ready"
                        Layout.fillWidth: true
                        showClickFeedback: true
                        onClicked: { scr.profileAsked = true; Roon.chooseCore(modelData.coreId); }
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Kirigami.Icon {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                                source: "computer-symbolic"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Kirigami.Heading { Layout.fillWidth: true; level: 3; text: card.modelData.name || ""; elide: Text.ElideRight }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: card.modelData.displayVersion || ""
                                    color: Kirigami.Theme.disabledTextColor
                                    elide: Text.ElideRight
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: card.ok ? "Online and ready" : [card.modelData.accessStatus, card.modelData.loadStatus].filter(t => !!t).join(", ")
                                    color: card.ok ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.neutralTextColor
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
                EmptyState {
                    Layout.fillWidth: true
                    visible: scr.step === "core" && ArcApi.cores.length === 0
                    iconName: "network-server"
                    text: "No Roon Server found"
                    hint: "Loom ARC lists the Roon Servers of your account."
                    actionText: "Search again"
                    actionIcon: "view-refresh"
                    onAction: ArcApi.call("discover")
                }
                RowLayout {
                    visible: scr.step === "core"
                    Layout.alignment: Qt.AlignHCenter
                    Controls.Label { text: "Signed in as " + (scr.session.email || ""); color: Kirigami.Theme.disabledTextColor }
                    Kirigami.LinkButton { text: "Sign out"; onClicked: ArcApi.call("logout") }
                }

                // ---- profiles
                Title { visible: scr.step === "profile"; text: "Who's listening today?" }
                Flow {
                    id: people
                    readonly property real cell: Kirigami.Units.gridUnit * 7
                    readonly property int count: scr.step === "profile" ? (Roon.profiles || []).length : 0
                    visible: scr.step === "profile"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Math.min(body.width, count * cell + Math.max(0, count - 1) * spacing)
                    spacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: scr.step === "profile" ? Roon.profiles : []
                        delegate: Controls.ItemDelegate {
                            id: person
                            required property var modelData
                            width: people.cell
                            text: modelData.name || ""
                            onClicked: { Roon.chooseProfile(modelData.id); scr.profileAsked = false; }
                            contentItem: ColumnLayout {
                                spacing: Kirigami.Units.smallSpacing
                                Components.Avatar {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                                    Layout.preferredHeight: Kirigami.Units.gridUnit * 5
                                    name: person.text
                                    source: person.modelData.image ? Roon.artUrl(person.modelData.image, 200, "1by1") : ""
                                }
                                Controls.Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: person.text; elide: Text.ElideRight }
                            }
                        }
                    }
                }
            }
            Item { Layout.preferredHeight: Kirigami.Units.gridUnit * 2 }
        }
    }

    Dialogs.FileDialog {
        id: keysFile
        title: "Choose the app constants file"
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: ArcApi.call("importConstants", { path: decodeURIComponent(String(selectedFile).replace(/^file:\/\//, "")) })
    }
}
