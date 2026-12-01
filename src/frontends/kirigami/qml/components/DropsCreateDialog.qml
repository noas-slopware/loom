import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The "Create your drop" dialog (`dialog_drops_create`, DT-81), opened from the Essentials strip's "Share your favorite parts →".
// Roon draws it with a web page the Core serves (dropsCreate.url) that talks to Roon's RoonRuntime bridge. This build has no web
// view (no QtWebEngine / QtWebView), so the dialog shows the page's own state (dropsCreate.state: the headline, the tracks, the
// per-profile "installed" flag) with the page's strings; the install flag goes to loomd (dropsCreateInstalled).
SheetDialog {
    id: root
    readonly property var info: Roon.dropsCreate || ({})
    readonly property var state: info.state || ({})
    readonly property var tracks: state.tracks || []
    readonly property bool installed: !!state.installed
    signal infoRequested
    readonly property url gotDrops: "https://go.roonlabs.com/Roon/gotdrops"

    title: "Create your drop"
    standardButtons: Kirigami.Dialog.NoButton
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    customFooterActions: [closeAction]
    readonly property Kirigami.Action closeAction: Kirigami.Action { text: "Close"; icon.name: "window-close"; onTriggered: root.close() }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            level: 3
            wrapMode: Text.Wrap
            text: root.state.headline || "Share your favorites"
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Create your own Drops and help others experience the music you love."
        }
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !root.state.tracks; running: visible }
        Repeater {
            model: root.tracks
            delegate: RowLayout {
                id: trackRow
                required property var modelData
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: trackRow.modelData.imageKey || ""
                    requestSize: 96
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: trackRow.modelData.title || "this track"; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "on " + (trackRow.modelData.albumTitle || "") + " by " + (root.state.artistName || "")
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                        elide: Text.ElideRight
                    }
                }
            }
        }
        Kirigami.Heading { Layout.fillWidth: true; level: 4; visible: !root.installed; text: "Install Drops on your phone and start creating" }
        Controls.Label {
            Layout.fillWidth: true
            visible: !root.installed
            wrapMode: Text.Wrap
            text: "Scan the code to install Drops on your phone and start creating"
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.installed
            wrapMode: Text.Wrap
            text: "Open this track in Drops to start creating"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                text: "Install Drops"
                highlighted: !root.installed
                onClicked: Qt.openUrlExternally(root.gotDrops)
            }
            Controls.Button {
                flat: true
                text: root.installed ? "What is Drops?" : "I've already installed Drops"
                onClicked: {
                    if (root.installed)
                        root.infoRequested();
                    else
                        Roon.muse("dropsCreateInstalled", { installed: true });
                }
            }
        }
    }
}
