import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The artist page's Shows tab (DT-67): the live shows nugs has of this artist as a grid with a year label over each run of the
// same year ("Loading shows..." while they come, "No nugs releases found" when there are none); "Show more" asks for the next 30
// (artistShowsMore). The Overview's "Shows" strip with Latest / Popular is `nugsRecent` (ArtistPage).
ColumnLayout {
    id: root
    property var ar: ({})
    readonly property var shows: ar.shows || ({})
    readonly property var rows: shows.rows || []
    // The rows cut by the sections: [{ label, rows }].
    readonly property var runs: {
        const out = [];
        let at = 0;
        for (const s of (shows.sections || [])) {
            out.push({ label: s.label, rows: rows.slice(at, at + s.count) });
            at += s.count;
        }
        if (at < rows.length)
            out.push({ label: "", rows: rows.slice(at) });
        return out;
    }
    spacing: Kirigami.Units.largeSpacing

    Controls.BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        visible: !!root.shows.loading && root.rows.length === 0
        running: visible
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: !!root.shows.loading
        horizontalAlignment: Text.AlignHCenter
        color: Kirigami.Theme.disabledTextColor
        text: root.shows.loadingText || "Loading shows..."
    }
    EmptyState {
        Layout.fillWidth: true
        visible: !root.shows.loading && root.rows.length === 0
        iconName: "media-optical-audio"
        text: root.shows.empty || "No nugs releases found"
    }
    Repeater {
        model: root.runs
        delegate: ColumnLayout {
            id: run
            required property var modelData
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading { Layout.fillWidth: true; visible: !!run.modelData.label; level: 2; text: run.modelData.label }
            AlbumFlowGrid {
                Layout.fillWidth: true
                rows: run.modelData.rows.map(r => Object.assign({}, r, { overline: r.showDate || r.date || "" }))
            }
        }
    }
    Controls.Button {
        Layout.alignment: Qt.AlignHCenter
        visible: !!root.shows.more && !root.shows.loading
        flat: true
        text: "Show more"
        icon.name: "arrow-down"
        onClicked: Roon.muse("artistShowsMore", {})
    }
}
