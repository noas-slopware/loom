import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > About, as Roon's tab: the Roon Server update card (UpdatesCard), a card per Roon Bridge on the network, the link tiles
// to Roon's sites and the other links (opened in the browser), "Privacy policy", "Terms and conditions", "Copyright info" and "The
// Team" (Roon's own notices, labelled as Roon's), and Loom's own About page and credits.
ColumnLayout {
    id: root
    // Roon's Store tile is for the US only (settings_roonstore_link shows by the account's country_code).
    readonly property var account: Roon.serverSettings.account || ({})
    readonly property bool usStore: account.country === "US"
    readonly property var tiles: [
        { title: "roonlabs.com", text: "Learn more about Roon’s features and how to get the most out of your listening.", url: "http://www.roonlabs.com", show: true },
        { title: "Roon Store", text: "Shop a curated selection of audio gear that works amazingly well with Roon.", url: "https://go.roonlabs.com/Roon/about-roonstore", show: root.usStore },
        { title: "Nucleus", text: "The silent, high-performance, power efficient Roon Server, designed by the Roon team.", url: "https://go.roonlabs.com/Roon/about-nucleus", show: true }
    ].filter(t => t.show)
    readonly property var links: [
        { title: "Roon ARC", text: "Download Roon ARC to access your library from anywhere.", url: "https://go.roonlabs.com/Roon/about-arc" },
        { title: "Roon Bridge", text: "Expand your Roon system by adding audio playback to your other devices.", url: "https://go.roonlabs.com/Roon/about-roonbridge" },
        { title: "ROCK", text: "Build your own Intel-based Roon Server using our do-it-yourself Roon OS installer.", url: "https://go.roonlabs.com/Roon/about-rock" },
        { title: "Roon Ready", text: "Learn about Roon’s streaming technology and the hundreds of products that use it.", url: "https://go.roonlabs.com/Roon/about-roonready" },
        { title: "Roon Tested", text: "Find out more about compatible audio devices from over 200 audio brands.", url: "https://go.roonlabs.com/Roon/about-roontested" },
        { title: "Partners", text: "Learn about hundreds of audio manufacturers that work with Roon.", url: "https://go.roonlabs.com/Roon/about-partners" }
    ]
    spacing: 0

    // Screenshot and deep-link hook: every dialog of this tab by name.
    function openDialog(which) {
        if (which === "copyright") copyright.open();
        else if (which === "team") team.open();
        else if (which === "help") help.open();
        else { updates.openDialog(which); bridges.openDialog(which); }
    }

    UpdatesCard { id: updates; Layout.fillWidth: true }
    RoonBridgeCards { id: bridges; Layout.fillWidth: true }

    // The three tiles: Roon blue, the name as the wordmark, then the sentence.
    GridLayout {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing * 2
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        Layout.maximumWidth: Kirigami.Units.gridUnit * 30
        Layout.alignment: Qt.AlignHCenter
        columns: width > Kirigami.Units.gridUnit * 30 ? 3 : 1
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.largeSpacing
        Repeater {
            model: root.tiles
            delegate: Controls.AbstractButton {
                id: tile
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                padding: Kirigami.Units.largeSpacing
                implicitHeight: tileCol.implicitHeight + padding * 2
                onClicked: Qt.openUrlExternally(modelData.url)
                background: Rectangle {
                    radius: Kirigami.Units.cornerRadius
                    color: Kirigami.Theme.highlightColor
                    opacity: tile.down ? 0.8 : tile.hovered ? 0.92 : 1
                }
                contentItem: ColumnLayout {
                    id: tileCol
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { Layout.fillWidth: true; text: tile.modelData.title; font.weight: Font.Bold; font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3; color: Kirigami.Theme.highlightedTextColor }
                    Controls.Label { Layout.fillWidth: true; text: tile.modelData.text; wrapMode: Text.Wrap; color: Kirigami.Theme.highlightedTextColor }
                }
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing * 2
        Repeater {
            model: root.links
            delegate: ColumnLayout {
                id: lk
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: lk.index > 0 }
                FormCard.FormLinkDelegate { text: lk.modelData.title; description: lk.modelData.text; url: lk.modelData.url }
            }
        }
    }

    // Privacy policy, Terms and conditions, Copyright info and The Team: small grey links.
    Flow {
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 30
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: Kirigami.Units.largeSpacing * 2
        Layout.leftMargin: Kirigami.Units.largeSpacing
        Layout.rightMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: [
                { text: "Privacy policy", url: "http://go.roonlabs.com/Roon/privacypolicy" },
                { text: "Terms and conditions", url: "http://go.roonlabs.com/Roon/termsconditions" },
                { text: "Copyright info", dlg: "copyright" },
                { text: "The Team", dlg: "team" }
            ]
            delegate: Controls.AbstractButton {
                id: sm
                required property var modelData
                text: modelData.text
                padding: Kirigami.Units.smallSpacing
                contentItem: Controls.Label { text: sm.text; font: Ui.smallFont; color: sm.hovered ? Kirigami.Theme.linkColor : Kirigami.Theme.disabledTextColor }
                background: null
                onClicked: { if (modelData.url) Qt.openUrlExternally(modelData.url); else if (modelData.dlg === "copyright") copyright.open(); else team.open(); }
            }
        }
    }

    FormCard.FormHeader { title: "About Loom" }
    FormCard.FormCard {
        FormCard.FormButtonDelegate {
            text: "About Loom " + Qt.application.version
            icon.name: "help-about"
            onClicked: if (Router.window) Router.window.showPage("about", "")
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: "Credits"
            description: "Protocol work builds on roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                       + "Native RAAT audio via raat-endpoint (GPL-3.0-or-later). "
                       + "Looks from KDE's Kirigami and Breeze. App icon: Lucide Spool (ISC)."
        }
    }

    CopyrightDialog { id: copyright }
    TeamDialog { id: team }
    SettingsHelpDialog { id: help }
}
