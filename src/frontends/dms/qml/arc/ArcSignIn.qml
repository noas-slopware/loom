import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom

// ARC's first run as one full-window layer: sign in with the Roon account (the browser does it, arcd gets the answer), choose a
// Roon Server, choose a profile. Before the first sign-in arcd downloads the app's keys from Roon's own ARC app, with its
// progress here. Also what shows while there is no arcd to talk to, or the other mode's daemon answered.
Popup {
    id: scr
    property string shot: ""             // screenshot runs: a step's name
    property bool daemonLate: false      // arcd starts in a moment: no message about it before 4 s are over
    property bool profileAsked: false    // a server was picked here: who listens is asked once

    readonly property var session: ArcApi.session
    readonly property string state_: session.state || ""
    readonly property var keys: ArcApi.constants
    readonly property bool keysFromConfig: keys.source === "config"   // a file named in arcd.conf: only the config can fix it
    readonly property bool keysPending: state_ !== "" && session.canLogin === false
    readonly property bool keysStopped: keys.state === "error" || keys.state === "cancelled"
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

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: step !== ""
    modal: true
    dim: false
    padding: 0
    closePolicy: Popup.NoAutoClose
    background: Rectangle { color: Theme.surface }

    component Para: StyledText {
        width: parent ? parent.width : 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Theme.onSurfaceVariant
    }
    component Title: Para {
        color: Theme.onSurface
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: Ui.fontSizeDisplay
        renderType: Text.QtRendering
    }
    component ErrorNote: Rectangle {
        property alias text: errorText.text
        property bool error: true
        width: parent ? parent.width : 0
        height: errorText.implicitHeight + Ui.spacingM * 2
        radius: Theme.radius("l")
        color: error ? Theme.errorContainer : Theme.secondaryContainer
        StyledText { id: errorText; x: Ui.spacingL; width: parent.width - x * 2; anchors.verticalCenter: parent.verticalCenter; color: parent.error ? Theme.onErrorContainer : Theme.onSecondaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    }

    contentItem: Flickable {
        id: flick
        contentHeight: Math.max(height, body.height + Ui.spacingXXL * 2)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Column {
            id: body
            width: Math.min(520, flick.width - Ui.spacingXL * 2)
            x: (flick.width - width) / 2
            y: Math.max(Ui.spacingXXL, (flick.height - height) / 2)
            spacing: Ui.spacingXL

            // ---- no arcd, or not arcd
            EmptyState {
                visible: scr.step === "daemon" || scr.step === "wrong"
                width: parent.width
                icon: "link_off"
                text: scr.step === "wrong" ? "This isn't arcd" : "Loom ARC can't reach arcd"
                hint: scr.step === "wrong" ? Roon.wrongDaemon : "arcd is the part of Loom ARC that talks to Roon and plays the music. Check that it's installed, then open Loom ARC again."
            }

            // ---- sign-in
            Rectangle {
                visible: scr.step === "login"
                anchors.horizontalCenter: parent.horizontalCenter
                width: 96; height: 96; radius: 48
                color: Theme.primaryContainer
                DIcon { anchors.centerIn: parent; name: "headphones"; size: 48; color: Theme.onPrimaryContainer }
            }
            Title { visible: scr.step === "login"; text: "Sign in to your Roon account" }
            Para {
                visible: scr.step === "login" && scr.state_ === "loggedOut" && !scr.keysPending
                text: "Loom ARC plays your Roon library on this device, at home or away. It needs a Roon Server that's set up for Roon ARC."
            }
            ErrorNote { visible: scr.step === "login" && !!scr.session.error && !!scr.session.canLogin; text: String(scr.session.error || "") }
            Column {
                visible: scr.step === "login" && scr.keysPending && !scr.keysFromConfig && !scr.keysStopped
                width: parent.width
                spacing: Ui.spacingM
                Para { text: "Getting Loom ARC ready…"; color: Theme.onSurface; font.weight: Ui.fontWeightMedium }
                Rectangle {
                    width: parent.width; height: 4; radius: 2
                    color: Theme.surfaceContainerHighest
                    Rectangle { height: parent.height; radius: 2; color: Theme.primary; width: parent.width * Math.min(1, (scr.keys.received || 0) / Math.max(1, scr.keys.total || 0)) }
                }
                Para {
                    function mb(n) { return (Number(n || 0) / 1e6).toFixed(1); }
                    font.pixelSize: Ui.fontSizeSmall
                    text: "Downloading the Roon ARC app's keys" + (scr.keys.total ? ": " + mb(scr.keys.received) + " of " + mb(scr.keys.total) + " MB" : "")
                }
                DButton { anchors.horizontalCenter: parent.horizontalCenter; variant: "text"; text: "Cancel"; onClicked: ArcApi.call("cancelConstants") }
            }
            ErrorNote {
                visible: scr.step === "login" && scr.keysPending && scr.keysFromConfig
                text: "arcd can't sign in: " + (scr.keys.error || scr.session.constantsError || "the constants file in arcd.conf doesn't load") + "."
            }
            ErrorNote {
                visible: scr.step === "login" && scr.keysPending && !scr.keysFromConfig && scr.keysStopped
                error: scr.keys.state === "error"
                text: error ? "Couldn't download the Roon ARC app's keys: " + (scr.keys.error || "") + ". Try again, or choose a constants file you have."
                            : "Download cancelled. Loom ARC needs the Roon ARC app's keys to sign in."
            }
            Row {
                visible: scr.step === "login" && scr.keysPending && !scr.keysFromConfig && scr.keysStopped
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Ui.spacingS
                DButton { variant: "tonal"; iconName: "folder_open"; text: "Choose file…"; onClicked: if (!Ui.sandboxed) keysFile.open() }
                DButton { iconName: "refresh"; text: "Try again"; onClicked: ArcApi.call("fetchConstants") }
            }
            DButton {
                visible: scr.step === "login" && scr.state_ === "loggedOut" && !!scr.session.canLogin
                anchors.horizontalCenter: parent.horizontalCenter
                buttonHeight: Ui.buttonHeightM
                iconName: "login"
                text: "Sign in"
                onClicked: ArcApi.login()
            }
            Column {
                visible: scr.step === "login" && (scr.state_ === "loggingIn" || scr.state_ === "awaitingBrowser")
                width: parent.width
                spacing: Ui.spacingM
                BusyIndicator { visible: scr.state_ === "loggingIn"; running: visible && scr.opened; anchors.horizontalCenter: parent.horizontalCenter }
                Para {
                    color: Theme.onSurface
                    text: scr.state_ !== "loggingIn" ? "Finish signing in in your browser. Loom ARC continues by itself."
                        : scr.keys.state === "resolving" ? "Signing in and checking the app's keys with Roon…" : "Signing in…"
                }
                Para { visible: address.visible; font.pixelSize: Ui.fontSizeSmall; text: "If the browser didn't open, open this address:" }
                Rectangle {
                    id: address
                    visible: scr.state_ === "awaitingBrowser" && ArcApi.loginUrl !== ""
                    width: parent.width
                    height: Math.min(120, addressText.implicitHeight + Ui.spacingM * 2)
                    radius: Theme.radius("s")
                    color: Theme.surfaceContainerHighest
                    clip: true
                    TextEdit {
                        id: addressText
                        x: Ui.spacingM; y: Ui.spacingM
                        width: parent.width - x * 2
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: ArcApi.loginUrl
                        color: Theme.onSurface
                        selectionColor: Theme.primary
                        selectedTextColor: Theme.onPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: Ui.fontSizeSmall
                    }
                }
                Row {
                    visible: address.visible
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: Ui.spacingS
                    DButton { variant: "text"; iconName: "refresh"; text: "Start over"; onClicked: ArcApi.login() }
                    DButton { variant: "tonal"; iconName: "open_in_new"; text: "Open browser"; onClicked: Ui.openExternal(ArcApi.loginUrl) }
                }
            }

            // ---- the account's Roon Servers
            Title { visible: scr.step === "core"; text: "Choose your Roon Server" }
            ErrorNote {
                visible: scr.step === "core" && !!ArcApi.connection.error && ArcApi.connection.state !== "connecting"
                text: "Couldn't connect to your Roon Server: " + (ArcApi.connection.error || "") + "."
            }
            Column {
                visible: scr.step === "core" && ArcApi.cores.length > 0
                width: parent.width
                spacing: 2
                Repeater {
                    model: scr.step === "core" ? ArcApi.cores : []
                    delegate: SettingRow {
                        required property var modelData
                        required property int index
                        readonly property bool ok: modelData.accessStatus === "ok" && modelData.loadStatus === "ready"
                        first: index === 0
                        last: index === ArcApi.cores.length - 1
                        interactive: true
                        iconName: "dns"
                        title: modelData.name || ""
                        detail: [modelData.displayVersion || "", ok ? "Online and ready" : [modelData.accessStatus, modelData.loadStatus].filter(t => !!t).join(", ")].filter(t => t !== "").join(" · ")
                        onClicked: { scr.profileAsked = true; Roon.chooseCore(modelData.coreId); }
                        trailing: DIcon { name: "chevron_right"; color: Theme.onSurfaceVariant }
                    }
                }
            }
            EmptyState {
                visible: scr.step === "core" && ArcApi.cores.length === 0
                width: parent.width
                icon: "dns"
                text: "No Roon Server found"
                hint: "Loom ARC lists the Roon Servers of your account."
                actionText: "Search again"
                actionIcon: "refresh"
                onAction: ArcApi.call("discover")
            }
            Row {
                visible: scr.step === "core"
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Ui.spacingS
                StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Signed in as " + (scr.session.email || ""); color: Theme.onSurfaceVariant }
                DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Sign out"; onClicked: ArcApi.call("logout") }
            }

            // ---- profiles
            Title { visible: scr.step === "profile"; text: "Who's listening today?" }
            Flow {
                id: people
                readonly property int count: scr.step === "profile" ? (Roon.profiles || []).length : 0
                visible: scr.step === "profile"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(body.width, count * 128 + Math.max(0, count - 1) * spacing)
                spacing: Ui.spacingM
                Repeater {
                    model: scr.step === "profile" ? Roon.profiles : []
                    delegate: Rectangle {
                        id: person
                        required property var modelData
                        width: 128
                        height: 144
                        radius: Theme.radius("l")
                        color: "transparent"
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.name || ""
                        function choose() { Roon.chooseProfile(modelData.id); scr.profileAsked = false; }
                        Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { choose(); ev.accepted = true; } }
                        StateLayer { radius: person.radius; hovered: personMouse.containsMouse || person.activeFocus; pressed: personMouse.pressed }
                        MouseArea { id: personMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: person.choose() }
                        CoverArt { anchors.horizontalCenter: parent.horizontalCenter; y: Ui.spacingM; width: 88; height: 88; circle: true; imageKey: person.modelData.image || ""; requestSize: 200; placeholderIcon: "person" }
                        StyledText { x: Ui.spacingS; width: parent.width - x * 2; y: 108; horizontalAlignment: Text.AlignHCenter; text: person.modelData.name || ""; font.weight: Ui.fontWeightMedium }
                    }
                }
            }
        }
    }

    FileDialog {
        id: keysFile
        title: "Choose the app constants file"
        nameFilters: ["JSON files (*.json)", "All files (*)"]
        onAccepted: ArcApi.call("importConstants", { path: decodeURIComponent(String(selectedFile).replace(/^file:\/\//, "")) })
    }
}
