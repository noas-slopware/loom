import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// My Library > Folders, as Roon lays it out: FAVORITES (folders hearted on their page),
// then FOLDERS, the storage roots, each with where it lives ("Core › / › Music").
DFlickable {
    id: root
    signal openFolder(string location, string path)
    readonly property real margin: Style.spacingXL
    readonly property var roots: Roon.list("folderRoots")
    readonly property var favorites: Roon.list("folderFavorites")
    // "loading", "ready" (the Core answered; one with no storage set up answers with no
    // roots) or what went wrong.
    readonly property string status: Roon.foldersStatus

    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
    Component.onCompleted: Roon.loadList("folders")
    // Opened before the Core's session was up (or it came back): ask again.
    readonly property string link: Roon.internalLink
    onLinkChanged: if (link === "connected") Roon.loadList("folders")

    component Section: LineText {
        topPadding: Style.spacingL
        bottomPadding: Style.spacingS
        leftPadding: Style.spacingS
        font.pixelSize: Style.fontSizeLarge
        font.weight: Style.fontWeightMedium
        color: Style.primary
    }
    component FolderRow: ListRow {
        id: row
        required property int index
        property var rows: null
        // The whole row (get() keeps location and path, which aren't roles).
        readonly property var modelData: rows ? rows.get(index) : ({})
        width: col.width
        height: 64
        first: index === 0
        last: rows !== null && index === rows.count - 1
        onClicked: root.openFolder(modelData.location, modelData.path)
        CoverArt {
            id: art
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 44; height: 44
            radius: Style.cornerRadiusS
            requestSize: 88
            imageKey: Roon.prefs.folderArt ? row.modelData.image || "" : ""
            placeholderIcon: "folder"
        }
        Column {
            anchors.left: art.right
            anchors.leftMargin: Style.spacingL
            anchors.right: trailing.left
            anchors.rightMargin: Style.spacingL
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: row.modelData.title || ""; font.pixelSize: Style.fontSizeLarge }
            LineText { width: parent.width; visible: text !== ""; text: row.modelData.subtitle || ""; color: Style.onSurfaceVariant }
        }
        LineText {
            id: trailing
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: row.modelData.trailing || ""
            color: Style.onSurfaceVariant
            font.features: { "tnum": 1 }
        }
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2   // full width, like the folder page and the other library lists
        spacing: 2

        PageHeader {
            title: "Folders"
            subtitle: root.roots.count === 1 ? "1 storage location" : root.roots.count > 1 ? root.roots.count + " storage locations" : ""
            bottomPadding: Style.spacingL
        }

        Section { text: "Favorites" }
        ListRow {
            visible: root.favorites.count === 0
            width: parent.width; height: Math.max(56, hint.implicitHeight + Style.spacingM * 2); first: true; last: true
            enabled: false
            LineText {
                id: hint
                width: parent.width
                anchors.verticalCenter: parent.verticalCenter
                text: "Click the favorite button on a folder to add it to your favorites"
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
        Repeater {
            model: root.favorites
            delegate: FolderRow { rows: root.favorites }
        }

        Section { text: "Folders" }
        Repeater {
            model: root.roots
            delegate: FolderRow { rows: root.roots }
        }
        LoadingState { width: parent.width; visible: root.roots.count === 0 && (root.status === "loading" || root.status === "") }
        EmptyState {
            width: parent.width
            visible: root.roots.count === 0 && root.status !== "loading" && root.status !== ""
            icon: root.status === "ready" ? "folder_off" : "error"
            text: root.status === "ready" ? "You don't have any watched folders in your library" : root.status
        }
    }
}
