import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Identify disc (dialog_identify_disc): suggestions from the disc's track layout, or a search by artist and album.
// Reads Roon.identify (mode "disc"); discIdentifyStart {mediaNumber}, discIdentifySearch {album, artist}, discIdentifyUseFileTags {on},
// discIdentifyBack. chosen({link: "identify", memberAlbumId, title}) for an album, chosen({link: "deny"}) for the set itself;
// manualRequested() is "Edit manually instead". The choice is saved with the album (editSave discs).
SheetDialog {
    id: root
    property int mediaNumber: 1
    signal chosen(var choice)
    signal manualRequested()
    readonly property var idn: Roon.identify || ({})
    readonly property bool mine: idn.mode === "disc"
    readonly property bool results: mine && !!idn.showingResults
    readonly property var rows: !mine ? [] : (results ? (idn.results || []) : (idn.suggestions || []))
    readonly property string discName: "Disc " + mediaNumber

    function openFor(n) {
        mediaNumber = n;
        activeFocusSeeded = false;
        Roon.muse("discIdentifyStart", { mediaNumber: n });
        open();
    }
    function search() {
        if (artist.text.trim() === "" && album.text.trim() === "")
            return;
        Roon.muse("discIdentifySearch", { album: album.text.trim(), artist: artist.text.trim() });
    }
    // Screenshot hook: a search as typed by the user.
    function shotSearch() { artist.text = "choko"; album.text = "Bonus"; search(); }
    onIdnChanged: if (mine && !activeFocusSeeded && idn.albumHint !== undefined) {
        activeFocusSeeded = true;
        album.text = idn.albumHint || "";
        artist.text = idn.artistHint || "";
    }
    property bool activeFocusSeeded: false
    onClosed: Roon.muse("identifyClear")

    title: mine && idn.title ? idn.title : "Identify disc"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Edit manually instead"; icon.name: "document-edit"; onTriggered: { root.close(); root.manualRequested(); } },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            text: root.mine ? (root.idn.text || "") : ""
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            text: "Fills in this disc's title, year and artwork from the album you pick."
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Artist" }
            Controls.TextField { id: artist; Layout.fillWidth: true; onAccepted: root.search() }
            Controls.Label { text: "Album" }
            Controls.TextField { id: album; Layout.fillWidth: true; onAccepted: root.search() }
            Controls.Label { text: "Use file tag info" }
            RowLayout {
                Controls.Switch {
                    checked: root.mine && !!root.idn.useFileTags
                    text: checked ? "Yes" : "No"
                    onToggled: Roon.muse("discIdentifyUseFileTags", { on: checked })
                }
                Item { Layout.fillWidth: true }
                Controls.Button { icon.name: "edit-find"; text: "Search"; onClicked: root.search() }
            }
        }
        Controls.Button {
            visible: root.results
            icon.name: "go-previous"
            text: "Back to suggestions"
            onClicked: Roon.muse("discIdentifyBack")
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: root.mine
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            text: root.results ? "Search results"
                : root.idn.phase === "Failed" ? "Couldn't look up suggestions"
                : root.idn.noSuggestions ? "No albums match this disc's track layout"
                : root.idn.phase === "Loading" ? "" : "Suggested from this disc's track layout"
        }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: root.mine && (root.results ? root.idn.searchPhase === "Loading" : root.idn.phase === "Loading")
            running: visible
        }
        // Columns "Artist", "Album", "Release year" of the search results.
        RowLayout {
            Layout.fillWidth: true
            visible: root.results && root.rows.length > 0 && !Kirigami.Settings.isMobile
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 8; text: "Artist"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.fillWidth: true; text: "Album"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5; text: "Release year"; color: Kirigami.Theme.disabledTextColor }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.mine && root.results && root.idn.searchPhase === "Done" && root.rows.length === 0
            text: root.idn.error || "No albums found. Try fewer words."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.mine && root.results && root.idn.searchPhase === "Failed"
            text: "The search failed."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.mine && !root.results && root.idn.phase !== "Loading" && root.rows.length <= 1 && (root.rows.length === 0 || !!root.rows[0].isSet)
            text: "Search by artist and album above, or leave the disc as \"" + root.discName + "\"."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 14, contentHeight)
            visible: root.rows.length > 0
            clip: true
            model: root.rows
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                readonly property bool isSet: !!modelData.isSet
                readonly property bool linked: !!modelData.linkedElsewhere
                width: ListView.view.width
                enabled: !linked
                implicitHeight: Kirigami.Units.gridUnit * 3.2
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    CoverImage {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                        visible: !row.isSet
                        imageKey: row.modelData.image || ""
                        requestSize: 96
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.isSet ? "This is the set you are editing. Choosing it leaves the disc as \"" + root.discName + "\"."
                                            : (row.modelData.title || "") + (row.modelData.year ? " (" + row.modelData.year + ")" : "")
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !row.isSet
                            text: row.linked ? "Already linked to another disc in this set." : (row.modelData.performedBy || "")
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
                onClicked: {
                    root.close();
                    if (row.isSet) root.chosen({ link: "deny" });
                    else root.chosen({ link: "identify", memberAlbumId: String(row.modelData.linkId), title: row.modelData.title || "" });
                }
            }
        }
    }
}
