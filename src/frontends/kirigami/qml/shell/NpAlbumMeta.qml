import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The Review page's metadata block (Roon's `albummetadata`), from Roon.nowPlayingFile.album: Length, Rating
// (half stars; a local album's rating can be changed here, as Roon's rating menu does), the "Pick" badge, Format,
// the album type, Duplicate, Dynamic range, Version, Released, Originally released, Recorded and Added.
ColumnLayout {
    id: root
    property var album: ({})
    property var fileInfo: ({})
    readonly property bool local: (album.source || "local") === "local"
    readonly property real lufs: Number(album.loudnessRange !== undefined ? album.loudnessRange : fileInfo.loudnessRange)
    readonly property int stars: Math.max(0, Number(album.profileRating) > 0 ? Number(album.profileRating) : (Number(album.rating) > 0 ? Number(album.rating) : 0))
    readonly property var rows: {
        const a = root.album, out = [];
        const add = (l, v) => { if (v !== undefined && v !== null && String(v) !== "") out.push({ label: l, value: String(v) }); };
        add("Length", a.lengthSeconds ? Ui.lengthText(a.lengthSeconds) : "");
        add("Format", a.format || a.formatLong || a.formatName || root.fileInfo.formatText || "");
        add("Type", a.typeLine || a.type || "");
        if (a.isDuplicate) add("Duplicate", "Yes");
        if (!isNaN(root.lufs) && root.lufs > 0) add("Dynamic range", root.lufs.toFixed(0));
        add("Version", a.version || "");
        add("Released", a.releaseDate || "");
        add("Originally released", a.originalReleaseDate || "");
        const rs = a.recordingStartDate || "", re = a.recordingEndDate || "";
        add("Recorded", rs && re && rs !== re ? rs + " to " + re : rs || re);
        add("Added", a.added || "");
        return out;
    }
    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        Layout.fillWidth: true
        visible: !!root.album.oid
        spacing: Kirigami.Units.largeSpacing
        ColumnLayout {
            spacing: 0
            Controls.Label { text: "Rating"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            StarRating {
                value: root.stars
                readOnly: !root.local
                onRated: n => Roon.muse("albumRating", n > 0 ? { oid: root.album.oid, stars: n } : { oid: root.album.oid, clear: true })
            }
        }
        Kirigami.Chip {
            visible: !!root.album.isPick
            text: "Pick"
            icon.name: "starred-symbolic"
            closable: false
            checkable: false
        }
    }
    Repeater {
        model: root.rows
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            Controls.Label { text: modelData.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
            Controls.Label { Layout.fillWidth: true; text: modelData.value; wrapMode: Text.Wrap }
        }
    }
}
