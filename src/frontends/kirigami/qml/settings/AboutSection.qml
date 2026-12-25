import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > About, as Roon's tab: the Roon Server update card (UpdatesCard), a card per Roon Bridge on the network, and Loom's own
// About page and credits. Roon's link tiles, privacy policy, terms, copyright / open source notices, help centre and team credits
// are Roon identity (marketing / legal) and are not shown.
ColumnLayout {
    id: root
    spacing: 0

    Component.onCompleted: if (Roon.appImageRelease !== "") Roon.muse("loomReleaseCheck", { current: Roon.appImageRelease })

    // Screenshot and deep-link hook: every dialog of this tab by name.
    function openDialog(which) {
        if (updates.item) updates.item.openDialog(which);
        if (bridges.item) bridges.item.openDialog(which);
    }

    Loader { id: updates; active: Roon.features.coreAdmin; visible: active; Layout.fillWidth: true; sourceComponent: UpdatesCard {} }
    Loader { id: bridges; active: Roon.features.audioDevices; visible: active; Layout.fillWidth: true; sourceComponent: RoonBridgeCards {} }

    FormCard.FormHeader { title: Roon.arcMode ? "About Loom ARC" : "About Loom" }
    FormCard.FormCard {
        FormCard.FormButtonDelegate {
            text: (Roon.arcMode ? "About Loom ARC " : "About Loom ") + Qt.application.version
            icon.name: "help-about"
            onClicked: if (Router.window) Router.window.showPage("about", "")
        }
        // AppImages only: nothing else tells their users about a new version.
        FormCard.FormDelegateSeparator { visible: newVersion.visible }
        FormCard.FormButtonDelegate {
            id: newVersion
            readonly property string newest: Roon.loomRelease.newest || ""
            visible: Roon.appImageRelease !== "" && newest !== ""
            text: "Loom " + newest.replace(/^v/, "") + " is available"
            description: "You have " + Roon.appImageRelease.replace(/^v/, "") + ". Open the download page"
            icon.name: "update-none"
            onClicked: Qt.openUrlExternally(Roon.loomRelease.url)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: "Credits"
            description: "Protocol work builds on roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                       + (Roon.arcMode ? "Audio by FFmpeg (LGPL-2.1-or-later), Apple's ALAC decoder (Apache-2.0), soxr (LGPL-2.1-or-later), bs2b (MIT), PipeWire (MIT) and alsa-lib (LGPL-2.1-or-later). "
                                       : "Native RAAT audio via raat-endpoint (GPL-3.0-or-later). ")
                       + "Looks from KDE's Kirigami and Breeze. App icon: Lucide Spool (ISC)."
        }
    }

}
