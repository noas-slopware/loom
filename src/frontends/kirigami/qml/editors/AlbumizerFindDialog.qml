import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Find missing tracks" dialog of the track grouping editor (dialog_albumizer_find_missing_tracks, ED-153): the search
// box "Search for tracks in your library" (albumizerFindMissing {text}, FileSearch), the intro, the count line, the columns
// "#", "Title", "Album", "Artist" with a tick per track, "Add 1 track to album" / "Add N tracks to album" (opens the add
// dialog, ED-152) and "Cancel". The results come in albumizer.findMissing {text, loading, failed, results, countText}.
IdentifyFrame {
    id: root
    maxUnits: 50
    property var albumizer: ({})
    property var checked: ({})
    readonly property var found: albumizer.findMissing || ({})
    readonly property var results: found.results && found.results.length !== undefined ? Array.from(found.results) : []
    readonly property var checkedOids: results.map(r => String(r.track)).filter(o => checked[o] === true)
    // The add dialog (ED-152) needs the album's discs; the window gives them.
    signal addRequested(var oids)

    function openFor() {
        checked = ({});
        searchField.text = found.text || "";
        open();
        searchField.forceActiveFocus();
    }
    function search() {
        const t = searchField.text.trim();
        if (t !== "") {
            checked = ({});
            Roon.muse("albumizerFindMissing", { text: t });
        }
    }
    onResultsChanged: {
        const keep = {};
        for (const r of results) if (checked[String(r.track)] === true) keep[String(r.track)] = true;
        checked = keep;
    }

    title: "Find missing tracks"
    primary: addAction
    actions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            id: addAction
            text: root.checkedOids.length === 1 ? "Add 1 track to album" : "Add " + root.checkedOids.length + " tracks to album"
            icon.name: "list-add"
            enabled: root.checkedOids.length > 0
            onTriggered: root.addRequested(root.checkedOids)
        }
    ]

    Item {
        implicitWidth: root.preferredWidth
        implicitHeight: root.bodyHeight
        ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        Controls.TextField {
            id: searchField
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.bottomMargin: 0
            placeholderText: "Search for tracks in your library"
            inputMethodHints: Qt.ImhNoPredictiveText
            onAccepted: root.search()
            Controls.ToolButton {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                icon.name: "edit-find"
                display: Controls.AbstractButton.IconOnly
                text: "Search"
                flat: true
                onClicked: root.search()
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Search tracks in your library by file name, artist, album, and track tags. This search can take a few seconds, so please be patient."
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: !!root.found.loading
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { running: parent.visible; implicitWidth: Kirigami.Units.iconSizes.medium; implicitHeight: implicitWidth }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: !!root.found.failed
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: "The search could not be completed."
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: !!root.found.countText
            text: root.found.countText || ""
            font.weight: Font.DemiBold
        }
        // Column captions.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: root.results.length > 0 && !root.narrow
            spacing: Kirigami.Units.largeSpacing
            Item { implicitWidth: Kirigami.Units.gridUnit * 2 }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 3.4; text: "#"; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 3; text: "Title"; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Album"; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Artist"; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: root.results.length > 0 }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.results
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: hit
                required property var modelData
                width: ListView.view.width
                highlighted: root.checked[String(modelData.track)] === true
                function toggle() { const c = Object.assign({}, root.checked); const k = String(modelData.track); if (c[k]) delete c[k]; else c[k] = true; root.checked = c; }
                onClicked: toggle()
                contentItem: GridLayout {
                    columns: root.narrow ? 2 : 5
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: 0
                    Controls.CheckBox {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                        Layout.rowSpan: root.narrow ? 2 : 1
                        checked: root.checked[String(hit.modelData.track)] === true
                        onToggled: hit.toggle()
                    }
                    Controls.Label { visible: !root.narrow; Layout.preferredWidth: Kirigami.Units.gridUnit * 3.4; text: hit.modelData.number || "" }
                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 3
                        text: root.narrow ? (hit.modelData.number ? hit.modelData.number + "  " : "") + (hit.modelData.title || "") : (hit.modelData.title || "")
                        elide: Text.ElideRight
                        font.weight: root.narrow ? Font.DemiBold : Font.Normal
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 2
                        text: (hit.modelData.album || "") + (root.narrow && hit.modelData.artist ? "  ·  " + hit.modelData.artist : "")
                        elide: Text.ElideRight
                        color: root.narrow ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                        font: root.narrow ? Ui.smallFont : Kirigami.Theme.defaultFont
                    }
                    Controls.Label { visible: !root.narrow; Layout.fillWidth: true; Layout.preferredWidth: 2; text: hit.modelData.artist || ""; elide: Text.ElideRight }
                }
            }
        }
        Item { Layout.fillHeight: true; visible: root.results.length === 0 }
    }
    }
}
