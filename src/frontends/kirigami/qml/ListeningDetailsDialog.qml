import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's listening details (dialog_profile_listening_details, HM-45): what you played over a span of Home's
// calendar. The header is "Since <date>", the date, or "Week of <date>" with the range ("11/9 - 11/16"), then
// three tabs: Genres (time and share), Performers and Albums (a bar scaled to the busiest one).
// openFor(first, last, tab) asks loomd (`listeningDetails`), the answer is prop listeningDetails.
SheetDialog {
    id: dlg
    readonly property var d: Roon.listeningDetails || ({})
    property string tab: "Genres"
    readonly property bool loading: !!d.loading || d.status === undefined
    readonly property var rows: tab === "Genres" ? (d.genres || []) : tab === "Performers" ? (d.performers || []) : (d.albums || [])
    readonly property real maxMinutes: tab === "Performers" ? Number(d.maxPerformer) || 1 : Number(d.maxAlbum) || 1
    readonly property real totalGenre: (d.genres || []).reduce((a, g) => a + (Number(g.minutes) || 0), 0)

    title: d.header || "Listening details"
    preferredWidth: Kirigami.Units.gridUnit * 28
    preferredHeight: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: dlg.close() } ]

    function openFor(first, last, startTab) {
        tab = startTab || "Genres";
        Roon.muse("listeningDetails", { first: first, last: last, tab: tab });
        open();
    }
    // All three lists come with the answer: a tab only switches the view.
    function pickTab(t) { tab = t; }
    onClosed: Roon.muse("listeningDetailsClear", {})
    function fmtHm(minutes) {
        const n = Math.round(Number(minutes) || 0);
        return n >= 60 ? Math.floor(n / 60) + "h " + (n % 60) + "m" : n + "m";
    }

    ColumnLayout {
        spacing: 0
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: dlg.d.range || ""; color: Kirigami.Theme.disabledTextColor }
            PageTabs {
                Layout.fillWidth: true
                currentId: dlg.tab
                tabs: [{ id: "Genres", label: "Genres" }, { id: "Performers", label: "Performers" }, { id: "Albums", label: "Albums" }]
                onSelected: id => dlg.pickTab(id)
            }
        }
        Controls.BusyIndicator { visible: dlg.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            Layout.preferredHeight: Kirigami.Units.gridUnit * 26
            clip: true
            model: dlg.rows
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                enabled: dlg.tab !== "Genres" && !!modelData.key
                onClicked: {
                    dlg.close();
                    if (dlg.tab === "Performers") root.openArtist(modelData.key);
                    else root.openAlbum(modelData.key);
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        visible: dlg.tab === "Performers"
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        name: row.modelData.title || ""
                        imageKey: row.modelData.image || ""
                        requestSize: 120
                    }
                    CoverImage {
                        visible: dlg.tab === "Albums"
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        imageKey: row.modelData.image || ""
                        requestSize: 120
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Ui.textGap
                        RowLayout {
                            Layout.fillWidth: true
                            Controls.Label {
                                Layout.fillWidth: true
                                text: row.modelData.title || ""
                                elide: Text.ElideRight
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                visible: dlg.tab === "Genres" && dlg.totalGenre > 0
                                text: Math.round(100 * (Number(row.modelData.minutes) || 0) / dlg.totalGenre) + "%"
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                            Controls.Label {
                                text: dlg.fmtHm(row.modelData.minutes)
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: dlg.tab === "Albums" && !!row.modelData.artist
                            text: row.modelData.artist || ""
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            visible: dlg.tab !== "Genres"
                            Layout.preferredHeight: Kirigami.Units.smallSpacing
                            radius: height / 2
                            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                            Rectangle {
                                height: parent.height
                                radius: height / 2
                                width: parent.width * Math.min(1, (Number(row.modelData.minutes) || 0) / dlg.maxMinutes)
                                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
                            }
                        }
                    }
                }
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                visible: !dlg.loading && dlg.rows.length === 0
                text: dlg.tab === "Genres" ? "No genres in this span." : dlg.tab === "Performers" ? "No performers in this span." : "No albums in this span."
                icon.name: "view-media-recent"
            }
        }
    }
}
