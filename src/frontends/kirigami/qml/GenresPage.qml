import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Genres (survey N11): a mosaic of photo tiles with the genre's name, sorted by number of albums
// (or by name, Roon's SORT BY menu). A tile opens the genre page.
Kirigami.ScrollablePage {
    id: pg
    title: "Genres"
    property var navArgs: ({})
    function reload() { Roon.loadList("genres"); }

    property string filterText: ""
    readonly property var rows: Roon.list("genres")
    RowSnapshot { id: snap; rows: pg.rows; filter: pg.filterText; fields: ["title"] }

    Component.onCompleted: reload()
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
        // The sort lives in loomd; its answer re-lists the genres.
    }

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * 15)))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - gap) * 0.56) + gap
        model: snap.items
        boundsBehavior: Flickable.StopAtBounds

        header: Item {
            width: grid.width
            height: headRow.implicitHeight + Kirigami.Units.largeSpacing
            RowLayout {
                id: headRow
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    visible: pg.width >= Kirigami.Units.gridUnit * 30
                    text: pg.rows.count > 0 ? Ui.plural(pg.rows.count, "genre") : ""
                    color: Kirigami.Theme.disabledTextColor
                }
                Item { Layout.fillWidth: true }
                SortButton { page: "genres" }
                Kirigami.SearchField {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 11
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 5
                    placeholderText: "Filter"
                    text: pg.filterText
                    onTextChanged: pg.filterText = text
                }
            }
        }

        delegate: Item {
            id: cell
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            Item {
                anchors.fill: parent
                anchors.margins: grid.gap / 2
                CoverImage {
                    anchors.fill: parent
                    imageKey: cell.modelData.image || ""
                    requestSize: 480
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: "view-media-genre"
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Kirigami.Units.cornerRadius * 2
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.22) }
                        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.68) }
                    }
                }
                Controls.Label {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.largeSpacing * 2
                    horizontalAlignment: Text.AlignHCenter
                    text: cell.modelData.title || ""
                    color: "white"
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
                    font.weight: Font.DemiBold
                    style: Text.Raised
                    styleColor: Qt.rgba(0, 0, 0, 0.5)
                }
                Controls.Label {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Kirigami.Units.smallSpacing * 1.5
                    text: cell.modelData.trailing || ""
                    color: Qt.rgba(1, 1, 1, 0.85)
                    font: Ui.smallFont
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Kirigami.Units.cornerRadius * 2
                    color: "white"
                    opacity: tap.containsMouse ? 0.1 : 0
                }
                MouseArea {
                    id: tap
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openGenre(cell.modelData.title)
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: pg.rows.count === 0 && pg.rows.loading
            running: visible
        }

        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: snap.items.length === 0 && !pg.rows.loading
            iconName: "view-media-genre"
            text: pg.filterText !== "" ? "No genres match “" + pg.filterText + "”" : "No genres found."
        }
    }
}
