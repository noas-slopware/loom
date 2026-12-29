import QtQuick
import qs.DCommon.Widgets
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Settings

// Settings > Account in Loom ARC: the Roon Server and the account it comes from, who listens, Offline mode, and the ways out.
Column {
    id: root
    spacing: 2
    function openDialog(which) {
        if (which === "signout") signOut.get().open();
        else if (which === "disconnect") disconnectDialog.get().open();
    }
    readonly property var core: ArcApi.cores.find(c => c.coreId === Roon.coreId) || ({})
    readonly property var conn: ArcApi.connection
    readonly property var profiles: Roon.profiles || []

    SettingsSectionLabel { text: "Roon Server" }
    SettingRow {
        first: true
        iconName: "dns"
        title: Roon.coreName || root.core.name || "No Roon Server"
        detail: [Roon.coreVersion || root.core.displayVersion || "",
                 ArcApi.offline.forced ? "Offline mode is on" : ({ connected: "Connected", connecting: "Connecting…", unreachable: "Can't be reached, trying again", error: "Error", idle: "Not connected" })[root.conn.state] || ""]
                .filter(t => t !== "").join(" · ") + (root.conn.error ? "\n" + root.conn.error : "")
        trailing: LoomButton { visible: root.conn.state !== "connected" && !ArcApi.offline.forced; buttonHeight: Style.buttonHeightXS; variant: "tonal"; iconName: "refresh"; text: "Reconnect"; onClicked: Roon.reconnect() }
    }
    ToggleRow {
        iconName: "cloud_off"
        title: "Offline mode"
        detail: "Only your downloads play, and nothing is sent to your Roon Server."
        checked: !!ArcApi.offline.forced
        onToggled: on => ArcApi.call("setOfflineMode", { on: on })
    }
    SettingRow {
        iconName: "sync"
        title: "Sync now"
        detail: "Get your library's changes from the Roon Server."
        trailing: LoomButton {
            buttonHeight: Style.buttonHeightXS; variant: "tonal"; text: "Sync"
            enabled: root.conn.state === "connected"
            onClicked: ArcApi.request("sync", {}, (ok, r) => ArcApi.say(ok ? "Your library is syncing." : String(r)))
        }
    }
    SettingRow {
        last: true
        iconName: "link_off"
        title: "Disconnect"
        detail: "Choose a different Roon Server."
        trailing: LoomButton { buttonHeight: Style.buttonHeightXS; variant: "outlined"; text: "Disconnect"; enabled: (Roon.coreId || "") !== ""; onClicked: disconnectDialog.get().open() }
    }

    SettingsSectionLabel { visible: root.profiles.length > 0; text: "Profile" }
    Repeater {
        model: root.profiles
        delegate: SettingRow {
            id: person
            required property var modelData
            required property int index
            first: index === 0
            last: index === root.profiles.length - 1
            selected: modelData.id === Roon.profileId
            interactive: !selected
            onClicked: Roon.chooseProfile(modelData.id)
            title: modelData.name || ""
            detail: selected ? "Library, history and picks are this profile's." : ""
            trailing: DIcon {
                size: Style.iconSize
                name: person.selected ? "check_circle" : "radio_button_unchecked"
                filled: person.selected
                color: person.selected ? Style.onSecondaryContainer : Style.onSurfaceVariant
            }
        }
    }

    SettingsSectionLabel { text: "Roon account" }
    SettingRow { first: true; iconName: "account_circle"; title: "Signed in as"; detail: ArcApi.session.email || "" }
    SettingRow {
        iconName: "translate"
        title: "Language of Roon's texts"
        detail: "Genres, roles and other names your Roon Server sends."
        trailing: ChoiceField {
            fieldWidth: 200
            options: (ArcApi.browse.availableUiLanguages || ["en"]).map(c => ({ value: c, label: Fmt.uiLanguageName(c) }))
            value: ArcApi.browse.uiLanguage || "en"
            onChoose: v => ArcApi.call("setBrowseSettings", { uiLanguage: v })
        }
    }
    SettingRow {
        last: true
        iconName: "logout"
        title: "Sign out"
        detail: "Loom ARC forgets your Roon account on this device."
        trailing: LoomButton { buttonHeight: Style.buttonHeightXS; variant: "outlined"; text: "Sign out"; onClicked: signOut.get().open() }
    }

    Lazy {
        id: disconnectDialog
        ConfirmDialog {
            heading: "Disconnect?"
            message: "Playback stops, and you choose a Roon Server again. Your downloads stay on this device."
            confirmText: "Disconnect"
            onConfirmed: Roon.muse("disconnectCore", {})
        }
    }
    Lazy {
        id: signOut
        ConfirmDialog {
            heading: "Sign out?"
            message: "Loom ARC forgets your Roon account on this device."
            confirmText: "Sign out"
            onConfirmed: ArcApi.call("logout")
        }
    }
}
