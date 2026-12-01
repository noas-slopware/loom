import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// My Artists, and Roon's composer browser: classical composers only by default ("4 of 879
// composers · Show all composers", remembered), round portraits with Roon's initials when a person
// has no photo, Roon's sort menu.
Kirigami.ScrollablePage {
    id: pg
    property bool composersMode: false
    property var navArgs: ({})
    function reload() {}

    readonly property string sortPageKey: composersMode ? "composers" : "artists"
    property var bar: null
    function openFocus() { if (bar) bar.focusOpen = true; }
    // Screenshot hooks (Main passes the page's key as navArgs.shot): see BrowserBar.shot.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: if (pg.bar) pg.bar.shot(String(pg.navArgs.shot))
    }
    readonly property var listModel: composersMode ? Roon.library("composers") : Roon.artists
    readonly property bool classical: Roon.composersClassicalOnly
    readonly property int shown: listModel ? listModel.total : 0
    readonly property int composerAll: Roon.composerCounts.all !== undefined ? Roon.composerCounts.all : -1
    function num(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0); }

    title: !composersMode ? "My Artists" : classical ? "My Classical Composers" : "My Composers"
    readonly property string countText: composersMode
        ? (classical && composerAll >= 0 ? num(shown) + " of " + num(composerAll) + " composers" : num(shown) + " composers")
        : num(shown) + " artists"

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * 9.5)))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth - gap + Kirigami.Units.gridUnit * 2.2
        model: pg.listModel
        boundsBehavior: Flickable.StopAtBounds

        header: Item {
            width: grid.width
            height: headCol.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headCol
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing
                // Roon: "4 of 879 composers · Show all composers" on one line.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: pg.countText
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        visible: pg.composersMode
                        text: "·"
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Kirigami.LinkButton {
                        visible: pg.composersMode
                        text: pg.classical ? "Show all composers" : "Show only classical composers"
                        onClicked: Roon.composersClassicalOnly = !pg.classical
                    }
                    Item { Layout.fillWidth: true }
                }
                BrowserBar {
                    id: browserBar
                    Layout.fillWidth: true
                    page: pg.sortPageKey
                    Component.onCompleted: pg.bar = browserBar
                }
            }
        }

        delegate: Item {
            id: cell
            required property var model
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                circle: true
                imageKey: cell.model.image || ""
                title: cell.model.name || cell.model.title || ""
                menuKind: pg.composersMode ? "composer" : "artist"
                menuOid: cell.model.oid || ""
                onClicked: root.openArtist(cell.model.key)
            }
        }

        // Roon's empty card: "You don't have any classical composers" + Show all composers.
        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0 && !!pg.listModel && !pg.listModel.loading
            iconName: "view-media-artist"
            text: pg.bar && pg.bar.narrowed ? (pg.composersMode ? "No composers match" : "No artists match")
                  : !pg.composersMode ? "You don't have any artists"
                  : pg.classical ? "You don't have any classical composers" : "You don't have any composers in your library"
            actionText: pg.composersMode && pg.classical && !(pg.bar && pg.bar.narrowed) ? "Show all composers" : ""
            onAction: Roon.composersClassicalOnly = false
        }
    }
}
