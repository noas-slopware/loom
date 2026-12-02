import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// My Library > Folders, as Roon lays it out: FAVORITES (folders hearted on their page), then
// FOLDERS, the storage roots, each with where it lives ("Core › / › Music") and its track count.
// A row's cover shows when Settings > "Folder browser shows cover art" is on.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    title: "Folders"

    readonly property var roots: Roon.list("folderRoots")
    readonly property var favorites: Roon.list("folderFavorites")
    // "loading", "ready" (the Core answered; a Core with no storage set up answers with no roots)
    // or what went wrong.
    readonly property string status: Roon.foldersStatus || ""

    function reload() { Roon.loadList("folders"); }
    // Screenshot hooks (Main: "folders@openFirst"): the first storage location, as soon as the Core has listed it.
    property string pendingHook: ""
    function openFirst() { pendingHook = "open"; runHook(); }
    function openFirstChooser() { pendingHook = "chooser"; runHook(); }
    function openFirstTracks() { pendingHook = "tracks"; runHook(); }
    function openPlaying() { pendingHook = "playing"; runHook(); }
    function runHook() {
        if (pendingHook === "" || roots.count === 0)
            return;
        const how = pendingHook;
        pendingHook = "";
        const p = Router.window.openFolder(roots.get(0).location, roots.get(0).path || "");
        if (p && how === "chooser")
            p.scheduleChooser();
        else if (p && how === "tracks")
            p.scheduleTracks();
        else if (p && how === "playing")
            p.pendingChain = [2, 0];
    }
    Connections { target: page.roots; function onCountChanged() { page.runHook(); } }

    Component.onCompleted: reload()
    // Opened before the Core's session was up (or it came back): ask again.
    readonly property string link: Roon.internalLink
    onLinkChanged: if (link === "connected") reload()

    component FolderRow: Controls.ItemDelegate {
        id: row
        required property int index
        property var rows: null
        readonly property var d: rows ? rows.get(index) || ({}) : ({})
        Layout.fillWidth: true
        topPadding: Ui.rowPadding
        bottomPadding: Ui.rowPadding
        onClicked: if (d.location) Router.window.openFolder(d.location, d.path || "")
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                imageKey: Roon.prefs.folderArt ? row.d.image || "" : ""
                requestSize: 120
                fallbackIcon: "folder"
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label {
                    Layout.fillWidth: true
                    text: row.d.title || ""
                    elide: Text.ElideRight
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: row.d.subtitle || ""
                    elide: Text.ElideRight
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
            }
            Controls.Label {
                visible: text !== "" && !page.narrow
                text: row.d.trailing || ""
                color: Kirigami.Theme.disabledTextColor
                font.features: { "tnum": 1 }
            }
            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                source: "go-next"
                isMask: true
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 26

    ColumnLayout {
        spacing: 0

        Controls.Label {
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            // On the section headers' and rows' text edge (their item padding), not 10 px left of it.
            Layout.leftMargin: favHeader.leftPadding
            Layout.rightMargin: favHeader.rightPadding
            visible: page.roots.count > 0
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: page.roots.count === 1 ? "1 storage location" : page.roots.count + " storage locations"
        }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: page.roots.count === 0 && (page.status === "loading" || page.status === "")
            running: visible
        }

        Kirigami.ListSectionHeader {
            id: favHeader
            Layout.fillWidth: true
            text: "Favorites"
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: page.favorites.count === 0
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Click the favorite button on a folder to add it to your favorites."
        }
        Repeater {
            model: page.favorites
            delegate: FolderRow { rows: page.favorites }
        }

        Kirigami.ListSectionHeader {
            Layout.fillWidth: true
            text: "Folders"
        }
        Repeater {
            model: page.roots
            delegate: FolderRow { rows: page.roots }
        }

        EmptyState {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            visible: page.roots.count === 0 && page.status === "ready"
            iconName: "folder"
            text: "You don't have any watched folders in your library."
            hint: "Folders you add in Roon's Storage settings show up here."
        }
    }
}
