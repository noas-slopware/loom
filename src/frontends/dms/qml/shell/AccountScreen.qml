import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// What Roon asks before anything else when the server has no account or no license (login.broo win_login, win_nolicense), as one
// full-window layer over prop `onboarding`. The browser does the sign-in; loomd gets its answer and the screen leaves by itself.
Popup {
    id: scr
    signal chooseCore
    signal openBackups
    readonly property var ob: Roon.onboarding || ({})
    readonly property string step: ob.step === "login" || ob.step === "license" ? ob.step : ""
    readonly property var login: ob.login || ({})
    readonly property var license: ob.license || ({})
    readonly property bool waiting: login.state === "waiting"
    readonly property bool busy: login.state === "starting" || login.state === "checking"
    property bool asked: false        // "Log in" was pressed in this window: only then does it open the browser
    property bool pasteOpen: false
    property bool aside: false        // the Backups page is open to restore one: back when that page is left
    property string bump: ""          // the server to disconnect
    onWaitingChanged: {
        if (waiting && asked) Ui.openExternal(login.url);
        if (waiting) asked = false;
        else pasteOpen = false;
    }
    onLicenseChanged: if (!(license.machines || []).some(m => m.id === bump)) bump = (license.machines || []).length === 1 ? license.machines[0].id : ""

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: step !== "" && !Roon.arcMode && !aside
    modal: true
    dim: false
    focus: true
    padding: 0
    closePolicy: Popup.NoAutoClose
    background: Rectangle { color: Style.hostSurface }

    component Para: LineText {
        width: parent ? parent.width : 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.onSurfaceVariant
    }
    component ErrorNote: Rectangle {
        property string text
        visible: text !== ""
        width: parent ? parent.width : 0
        height: errorText.implicitHeight + Style.spacingM * 2
        radius: Style.cornerRadiusL
        color: Style.errorContainer
        LineText { id: errorText; text: parent.text; x: Style.spacingL; width: parent.width - x * 2; anchors.verticalCenter: parent.verticalCenter; color: Style.onErrorContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    }

    contentItem: DFlickable {
        id: flick
        contentHeight: Math.max(height, body.height + (Style.spacingXL + Style.spacingS) * 2)
        clip: true
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Column {
            id: body
            width: Math.min(520, flick.width - Style.spacingXL * 2)
            x: (flick.width - width) / 2
            y: Math.max((Style.spacingXL + Style.spacingS), (flick.height - height) / 2)
            spacing: Style.spacingXL

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 96; height: 96; radius: 48
                color: Style.primaryContainer
                DIcon { anchors.centerIn: parent; name: scr.step === "login" ? "account_circle" : scr.license.kind === "offline" ? "wifi_off" : scr.license.kind === "move" ? "swap_horiz" : "dns"; size: 48; color: Style.onPrimaryContainer }
            }
            Para {
                text: scr.step === "login" ? "Log in to Roon" : scr.license.title || ""
                color: Style.onSurface
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.compact ? Style.fontSizeXXLarge : Style.fontSizeDisplay
                renderType: Text.QtRendering
            }

            // ---- the account
            Para { visible: scr.step === "login" && !scr.waiting && !scr.busy; text: (scr.login.text || "") + " If you already have a Roon account, log in now." }
            ErrorNote { text: scr.step === "login" ? scr.login.error || "" : scr.license.error || "" }
            Para { visible: scr.step === "login" && scr.login.supported === false; text: "This Roon Server is too old for signing in from Loom. Update it first." }
            DLoadingIndicator { visible: scr.step === "login" ? scr.busy : !!scr.license.busy; running: visible && scr.opened; anchors.horizontalCenter: parent.horizontalCenter }
            Para { visible: scr.step === "login" && scr.login.state === "checking"; text: "Logging in…"; color: Style.onSurface }
            LoomButton {
                visible: scr.step === "login" && !scr.waiting && !scr.busy
                enabled: scr.login.supported !== false
                anchors.horizontalCenter: parent.horizontalCenter
                buttonHeight: Style.buttonHeightM
                iconName: "login"
                text: "Log in"
                onClicked: { scr.asked = true; Roon.muse("accountSignIn", {}); }
            }
            Column {
                visible: scr.step === "login" && scr.waiting
                width: parent.width
                spacing: Style.spacingL
                Para { text: "Finish logging in in your browser. Loom continues by itself."; color: Style.onSurface }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: Style.spacingS
                    LoomButton { variant: "text"; text: "Cancel"; onClicked: Roon.muse("accountSignInCancel", {}) }
                    LoomButton { variant: "tonal"; iconName: "open_in_new"; text: "Open browser again"; onClicked: Ui.openExternal(scr.login.url) }
                }
                LinkText { visible: !scr.pasteOpen; anchors.horizontalCenter: parent.horizontalCenter; text: "The browser is done, but nothing happens"; color: Style.primary; onActivated: { scr.pasteOpen = true; pasteField.focusAndSelect(); } }
                Column {
                    visible: scr.pasteOpen
                    width: parent.width
                    spacing: Style.spacingS
                    Para { text: "Copy the address the browser stopped at (it starts with roon://login) and paste it here." }
                    LoomTextField { id: pasteField; width: parent.width; labelText: "roon://login?code=…"; onAccepted: pasteButton.clicked() }
                    LoomButton { id: pasteButton; anchors.right: parent.right; variant: "tonal"; text: "Continue"; enabled: pasteField.text.trim() !== ""; onClicked: { Roon.muse("accountSignInCode", { url: pasteField.text.trim() }); pasteField.text = ""; } }
                }
            }

            // ---- the license
            Para { visible: scr.step === "license"; text: scr.license.text || "" }
            Column {
                visible: scr.step === "license" && scr.license.kind === "move"
                width: parent.width
                spacing: 2
                Repeater {
                    model: scr.step === "license" ? scr.license.machines || [] : []
                    delegate: SettingRow {
                        id: machine
                        required property var modelData
                        required property int index
                        readonly property bool chosen: !!scr && scr.bump === modelData.id
                        first: index === 0
                        last: index === (scr.license.machines || []).length - 1
                        interactive: true
                        selected: chosen
                        iconName: "dns"
                        title: modelData.name || ""
                        detail: "Currently connected"
                        onClicked: scr.bump = modelData.id
                        trailing: DIcon { size: Style.iconSize; visible: machine.chosen; name: "check"; color: Style.onSecondaryContainer }
                    }
                }
                Item { width: 1; height: Style.spacingL }
                Para { text: "Your new server:" }
                SettingRow { first: true; last: true; iconName: "dns"; title: scr.license.server || "Roon Server"; detail: "Ready to connect" }
            }
            Row {
                visible: scr.step === "license"
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Style.spacingS
                LoomButton { variant: "text"; text: "Not right now"; onClicked: Roon.muse("accountLater", {}) }
                LoomButton { variant: scr.license.kind === "move" ? "tonal" : "filled"; iconName: "refresh"; text: "Retry"; enabled: !scr.license.busy; onClicked: Roon.muse("accountRetry", {}) }
                LoomButton { visible: scr.license.kind === "move"; variant: "filled"; text: "Switch"; enabled: scr.bump !== "" && !scr.license.busy; onClicked: Roon.muse("accountUseMachine", { id: scr.bump }) }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Style.spacingS
                LoomButton { visible: scr.step === "login"; variant: "text"; text: "Restore a backup"; onClicked: scr.openBackups() }
                LoomButton { visible: scr.step === "license"; variant: "text"; text: "Log out"; onClicked: Roon.muse("accountSignOut", {}) }
                LoomButton { variant: "text"; text: "Select a different Roon Server"; onClicked: scr.chooseCore() }
            }
        }
    }
}
