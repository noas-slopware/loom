import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One of the composition page's people strips (DT-94): "Top performers", "Top conductors", "Top ensembles".
// Tiles with photo and name; a tap opens the artist at the Discography, Roon's "Recordings" of this work.
// "View all" opens the whole list (component_view_all_artists_with_works).
Shelf {
    id: strip
    property var rows: []
    property string workTitle: ""
    property int shown: 12
    signal picked(var person)

    model: (rows || []).slice(0, shown)
    visible: (rows || []).length > 0
    showMore: (rows || []).length > shown
    moreText: "View all"
    itemWidth: Kirigami.Units.gridUnit * 8
    itemHeight: itemWidth + Kirigami.Units.gridUnit * 3.4
    onMore: all.open()
    function openAll() { all.open(); }

    delegate: AlbumCell {
        required property var modelData
        width: strip.itemWidth
        height: strip.itemHeight
        circle: true
        imageKey: modelData.image || ""
        title: modelData.title || modelData.name || ""
        subtitle: modelData.subtitle || ""
        subtitleLines: 1
        menuKind: "artist"
        menuOid: modelData.oid || ""
        onClicked: strip.picked(modelData)
    }

    SheetDialog {
        id: all
        title: strip.title
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        ListView {
            id: list
            implicitHeight: Math.min(Kirigami.Units.gridUnit * 24, contentHeight)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: strip.rows
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                onClicked: { all.close(); strip.picked(modelData); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    CoverImage {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        imageKey: modelData.image || ""
                        requestSize: 120
                        round: true
                        fallbackIcon: "view-media-artist"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title || modelData.name || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: modelData.subtitle || ""
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                }
            }
        }
    }
}
