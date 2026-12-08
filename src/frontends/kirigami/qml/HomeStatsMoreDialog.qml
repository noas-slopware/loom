import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Home's "Your top artists", "Your top releases" and "Your top genres": the full ranked list by
// listening time, with its own period (it is its own query, so the Home card's period doesn't move).
// Roon.homeStatsMore = { kind, period, periods: ["week", "month", "year", "alltime"] (the Core's ValidPeriods), loading,
// failed, max, rows:[{ key, oid, title, image, minutes, artist }] }; {} until asked. Built when first opened (Main's Loader).
SheetDialog {
    id: dlg
    property string kind: "artists"
    readonly property var m: Roon.homeStatsMore || ({})
    // Roon's period dropdown: "Last week", "Last month", "Last year", "All time". Until this kind's answer is there it shows
    // the period the dialog asked with (no period = the Home card's) and Roon's four.
    readonly property var periodNames: ({ week: "Last week", month: "Last month", year: "Last year", alltime: "All time" })
    readonly property bool answered: m.kind === kind
    readonly property var periods: ((answered && m.periods && m.periods.length > 0) ? m.periods : ["week", "month", "year", "alltime"])
        .map(p => ({ id: String(p), text: periodNames[p] || String(p) }))
    // Picked but not answered yet; the Core's answer replaces it.
    property string pending: ""
    onMChanged: if (answered && !m.loading) pending = ""
    readonly property string period: pending || (answered && m.period ? String(m.period) : homePeriod)
    readonly property string homePeriod: String((Roon.home && Roon.home.stats7 && Roon.home.stats7.period) || Roon.homeStatsPeriod() || "week")
    readonly property var rows: m.kind === kind ? (m.rows || []) : []
    readonly property bool loading: m.kind !== kind || !!m.loading
    title: kind === "artists" ? "Your top artists" : kind === "albums" ? "Your top releases" : "Your top genres"
    preferredWidth: Kirigami.Units.gridUnit * 28
    preferredHeight: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: dlg.close() } ]
    function openFor(k) {
        kind = k;
        pending = "";
        Roon.loadHomeStatsMore(k);
        open();
    }
    onClosed: Roon.clearHomeStatsMore()
    function fmtHm(minutes) {
        const n = Math.round(Number(minutes) || 0);
        return n >= 60 ? Math.floor(n / 60) + "h " + (n % 60) + "m" : n + "m";
    }

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; text: dlg.rows.length > 0 ? dlg.rows.length + (dlg.kind === "genres" ? " genres" : " listed") : ""; color: Kirigami.Theme.disabledTextColor }
            Controls.ComboBox {
                id: period
                textRole: "text"
                valueRole: "id"
                model: dlg.periods
                currentIndex: Math.max(0, dlg.periods.findIndex(p => p.id === dlg.period))
                onActivated: {
                    if (currentValue === dlg.period)
                        return;
                    dlg.pending = currentValue;
                    Roon.loadHomeStatsMore(dlg.kind, currentValue);
                }
            }
        }
        Controls.BusyIndicator { visible: dlg.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 26
            clip: true
            model: dlg.rows
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                required property int index
                width: ListView.view.width
                onClicked: {
                    dlg.close();
                    if (dlg.kind === "artists") root.openArtist(modelData.key);
                    else if (dlg.kind === "albums") root.openAlbum(modelData.key);
                    else root.openGenre(modelData.title);
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Label { text: row.index + 1; color: Kirigami.Theme.disabledTextColor; Layout.minimumWidth: Kirigami.Units.gridUnit * 1.5; horizontalAlignment: Text.AlignRight; font.features: { "tnum": 1 } }
                    PersonAvatar {
                        visible: dlg.kind === "artists"
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        name: row.modelData.title || row.modelData.name || ""
                        imageKey: row.modelData.image || ""
                        requestSize: 120
                    }
                    CoverImage {
                        visible: dlg.kind !== "artists"
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                        Layout.preferredHeight: Layout.preferredWidth
                        imageKey: row.modelData.image || ""
                        requestSize: 120
                        radius: dlg.kind === "genres" ? Kirigami.Units.cornerRadius * 2 : Kirigami.Units.cornerRadius
                        fallbackIcon: "view-media-genre"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Ui.textGap
                        RowLayout {
                            Layout.fillWidth: true
                            Controls.Label { Layout.fillWidth: true; text: row.modelData.title || row.modelData.name || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                            Controls.Label { text: dlg.fmtHm(row.modelData.minutes); color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: dlg.kind === "albums" && !!(row.modelData.artist || row.modelData.subtitle)
                            text: row.modelData.artist || row.modelData.subtitle || ""
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Kirigami.Units.smallSpacing
                            radius: height / 2
                            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                            Rectangle {
                                height: parent.height
                                radius: height / 2
                                width: parent.width * Math.min(1, (Number(row.modelData.minutes) || 0) / Math.max(1, Number(dlg.m.max) || 1))
                                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
                            }
                        }
                    }
                }
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: !dlg.loading && dlg.rows.length === 0
                text: dlg.m.failed ? "Couldn't load this list." : "Nothing listened to in this period."
            }
        }
    }
}
