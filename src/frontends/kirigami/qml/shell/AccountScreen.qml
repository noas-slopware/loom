import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// What Roon asks before anything else when the server has no account or no license (login.broo win_login, win_nolicense), as one
// full-window layer over prop `onboarding`. The browser does the sign-in; loomd gets its answer and the screen leaves by itself.
Controls.Popup {
    id: scr
    property var window: null
    signal chooseCore
    signal openBackups
    readonly property var ob: Roon.onboarding || ({})
    readonly property string step: ob.step === "login" || ob.step === "license" ? ob.step : ""
    readonly property var login: ob.login || ({})
    readonly property var license: ob.license || ({})
    readonly property var machines: license.machines || []
    readonly property bool waiting: login.state === "waiting"
    readonly property bool busy: login.state === "starting" || login.state === "checking"
    property bool asked: false        // "Log in" was pressed in this window: only then does it open the browser
    property bool pasteOpen: false
    property bool aside: false        // the Backups page is open to restore one: back when that page is left
    property string bump: ""          // the server to disconnect
    onWaitingChanged: {
        if (waiting && asked) browse();
        if (waiting) asked = false;
        else pasteOpen = false;
    }
    onMachinesChanged: if (!machines.some(m => m.id === bump)) bump = machines.length === 1 ? machines[0].id : ""
    function browse() { if (!Roon.mock) Qt.openUrlExternally(login.url); }

    parent: Controls.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: step !== "" && !Roon.arcMode && !aside
    modal: true
    dim: false
    focus: true
    padding: 0
    closePolicy: Controls.Popup.NoAutoClose
    background: Rectangle { color: Kirigami.Theme.backgroundColor }

    component Para: Controls.Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
    }

    contentItem: Controls.ScrollView {
        id: view
        contentWidth: availableWidth
        Item {
            width: view.availableWidth
            implicitHeight: Math.max(view.availableHeight, body.implicitHeight + Kirigami.Units.gridUnit * 4)
            ColumnLayout {
                id: body
                anchors.centerIn: parent
                width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 26)
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                    Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                    source: scr.step === "login" ? "user-identity" : scr.license.kind === "offline" ? "network-disconnect" : "computer"
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: scr.step === "login" ? "Log in to Roon" : scr.license.title || ""
                }

                // ---- the account
                Para { visible: scr.step === "login" && !scr.waiting && !scr.busy; text: (scr.login.text || "") + " If you already have a Roon account, log in now." }
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    type: Kirigami.MessageType.Error
                    text: scr.step === "login" ? scr.login.error || "" : scr.license.error || ""
                    visible: text !== ""
                }
                Para { visible: scr.step === "login" && scr.login.supported === false; text: "This Roon Server is too old for signing in from Loom. Update it first." }
                Controls.BusyIndicator { visible: scr.step === "login" ? scr.busy : !!scr.license.busy; running: visible && scr.opened; Layout.alignment: Qt.AlignHCenter }
                Para { visible: scr.step === "login" && scr.login.state === "checking"; text: "Logging in…" }
                Controls.Button {
                    visible: scr.step === "login" && !scr.waiting && !scr.busy
                    enabled: scr.login.supported !== false
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Kirigami.Units.largeSpacing
                    icon.name: "go-next"
                    text: "Log in"
                    highlighted: true
                    onClicked: { scr.asked = true; Roon.muse("accountSignIn", {}); }
                }
                Para { visible: scr.step === "login" && scr.waiting; text: "Finish logging in in your browser. Loom continues by itself." }
                RowLayout {
                    visible: scr.step === "login" && scr.waiting
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Kirigami.Units.largeSpacing
                    Controls.Button { text: "Cancel"; icon.name: "dialog-cancel"; onClicked: Roon.muse("accountSignInCancel", {}) }
                    Controls.Button { text: "Open browser again"; icon.name: "internet-web-browser"; onClicked: scr.browse() }
                }
                Kirigami.LinkButton {
                    visible: scr.step === "login" && scr.waiting && !scr.pasteOpen
                    Layout.alignment: Qt.AlignHCenter
                    text: "The browser is done, but nothing happens"
                    onClicked: { scr.pasteOpen = true; pasteField.forceActiveFocus(); }
                }
                Para { visible: scr.step === "login" && scr.waiting && scr.pasteOpen; text: "Copy the address the browser stopped at (it starts with roon://login) and paste it here." }
                RowLayout {
                    visible: scr.step === "login" && scr.waiting && scr.pasteOpen
                    Layout.fillWidth: true
                    Controls.TextField { id: pasteField; Layout.fillWidth: true; placeholderText: "roon://login?code=…"; onAccepted: if (pasteButton.enabled) pasteButton.clicked() }
                    Controls.Button { id: pasteButton; text: "Continue"; enabled: pasteField.text.trim() !== ""; onClicked: { Roon.muse("accountSignInCode", { url: pasteField.text.trim() }); pasteField.text = ""; } }
                }

                // ---- the license
                Para { visible: scr.step === "license"; text: scr.license.text || "" }
                Kirigami.AbstractCard {
                    visible: scr.step === "license" && scr.license.kind === "move"
                    Layout.fillWidth: true
                    contentItem: ColumnLayout {
                        spacing: 0
                        Repeater {
                            model: scr.step === "license" ? scr.machines : []
                            delegate: Controls.RadioDelegate {
                                required property var modelData
                                Layout.fillWidth: true
                                text: modelData.name || ""
                                checked: scr.bump === modelData.id
                                onClicked: scr.bump = modelData.id
                            }
                        }
                    }
                }
                Para { visible: scr.step === "license" && scr.license.kind === "move"; text: "Your new server: " + (scr.license.server || "Roon Server") }
                RowLayout {
                    visible: scr.step === "license"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Kirigami.Units.largeSpacing
                    Controls.Button { text: "Not right now"; onClicked: Roon.muse("accountLater", {}) }
                    Controls.Button { text: "Retry"; icon.name: "view-refresh"; enabled: !scr.license.busy; onClicked: Roon.muse("accountRetry", {}) }
                    Controls.Button { visible: scr.license.kind === "move"; text: "Switch"; highlighted: true; enabled: scr.bump !== "" && !scr.license.busy; onClicked: Roon.muse("accountUseMachine", { id: scr.bump }) }
                }

                Flow {
                    id: others
                    Layout.alignment: Qt.AlignHCenter
                    Layout.topMargin: Kirigami.Units.gridUnit
                    Layout.fillWidth: true
                    Layout.maximumWidth: restore.width + logout.width + other.width + spacing
                    spacing: Kirigami.Units.gridUnit
                    Kirigami.LinkButton { id: restore; visible: scr.step === "login"; width: visible ? implicitWidth : 0; text: "Restore a backup"; onClicked: scr.openBackups() }
                    Kirigami.LinkButton { id: logout; visible: scr.step === "license"; width: visible ? implicitWidth : 0; text: "Log out"; onClicked: Roon.muse("accountSignOut", {}) }
                    Kirigami.LinkButton { id: other; text: "Select a different Roon Server"; onClicked: scr.chooseCore() }
                }
            }
        }
    }
}
