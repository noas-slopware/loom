import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "view all tracks" of a Home feature card (featured_covered_performer_view_all_tracks): the card's tracks as rows
// (home.featured[].trackRows). A tap plays the list from that row (playSelection {kind: "track", oids, how: "now"}).
SheetDialog {
    id: root
    property var rows: []
    property string heading: ""
    title: heading
    preferredWidth: Kirigami.Units.gridUnit * 36
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]
    padding: 0

    function openFor(title, trackRows) { heading = title || ""; rows = trackRows || []; open(); }

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: Ui.plural(root.rows.length, "track")
            color: Kirigami.Theme.disabledTextColor
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.rows
            delegate: TrackRow {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                track: modelData
                showImage: true
                context: "tracks"
                onActivated: Roon.muse("playSelection", { kind: "track", oids: root.rows.slice(index).map(t => String(t.oid)), how: "now" })
            }
        }
    }
}
