import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "File tags" dialog (dialog_file_tags, ED-119): a scrolling list of name / value pairs, opened by the info icon of a
// file row in the metadata wizard and the track grouping editor. openFor(tags, heading): tags is [{key, value}] (the shape
// of the file info's `fileTags`), a {name: value} map, or "name=value|name=value" (screenshot hook; "sample" fills examples).
SheetDialog {
    id: root
    property var tags: []
    property string heading: ""

    function normalize(t) {
        if (typeof t === "string") {
            if (t === "sample")
                return [{ key: "ALBUM", value: "Sample album" }, { key: "ALBUMARTIST", value: "Sample artist" }, { key: "ARTIST", value: "Sample artist" },
                        { key: "DATE", value: "2026" }, { key: "DISCNUMBER", value: "1" }, { key: "GENRE", value: "Pop" },
                        { key: "MUSICBRAINZ_TRACKID", value: "0a1b2c3d-4e5f-6789-abcd-0123456789ab" },
                        { key: "REPLAYGAIN_TRACK_GAIN", value: "-7.35 dB" }, { key: "TITLE", value: "Sample track" }, { key: "TRACKNUMBER", value: "1" }];
            return t.split("|").filter(p => p !== "").map(p => ({ key: p.split("=")[0], value: p.split("=").slice(1).join("=") }));
        }
        if (t && typeof t === "object" && t.length !== undefined)
            return Array.from(t).map(p => ({ key: String(p.key !== undefined ? p.key : (p.name || "")), value: String(p.value !== undefined && p.value !== null ? p.value : "") }));
        if (t && typeof t === "object")
            return Object.keys(t).map(k => ({ key: k, value: String(t[k]) }));
        return [];
    }
    function openFor(t, h) {
        tags = normalize(t);
        heading = String(h || "");
        open();
    }

    title: "File tags"
    preferredWidth: Kirigami.Units.gridUnit * 30
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.heading !== ""
            text: root.heading
            elide: Text.ElideMiddle
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.tags.length === 0
            text: "This file has no tags."
            color: Kirigami.Theme.disabledTextColor
        }
        Repeater {
            model: root.tags
            delegate: ColumnLayout {
                id: tagRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Separator { Layout.fillWidth: true; visible: tagRow.index > 0 }
                GridLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    columns: root.sheet ? 1 : 2
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: 0
                    Controls.Label {
                        Layout.preferredWidth: root.sheet ? -1 : Kirigami.Units.gridUnit * 14
                        Layout.fillWidth: root.sheet
                        Layout.alignment: Qt.AlignTop
                        text: tagRow.modelData.key
                        font: root.sheet ? Ui.smallFont : Kirigami.Theme.defaultFont
                        color: Kirigami.Theme.disabledTextColor
                        wrapMode: Text.WrapAnywhere
                    }
                    Kirigami.SelectableLabel {
                        Layout.fillWidth: true
                        text: tagRow.modelData.value
                        wrapMode: TextEdit.WrapAnywhere
                    }
                }
            }
        }
    }
}
