import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_disc_versions`: "Other versions" of the album a disc of a box set is. Opening asks discVersions {disc, key}
// (loaded on open); the rows (`album.discVersions.rows`, by quality) show the version name, "N tracks", "Mixed track
// formats" or the format and the library / TIDAL / Qobuz / KKBOX marks; a tap goes to that album. Closing sends discVersionsClear.
SheetDialog {
    id: root
    property int disc: 1
    property string memberKey: ""
    readonly property var dv: Roon.album && Roon.album.discVersions && Number(Roon.album.discVersions.disc) === disc ? Roon.album.discVersions : null
    readonly property var rows: dv && dv.rows ? dv.rows : []
    readonly property bool loading: !dv || !!dv.loading

    function openFor(n, key) {
        disc = n;
        memberKey = key || "";
        Roon.muse("discVersions", memberKey !== "" ? { disc: n, key: memberKey } : { disc: n });
        open();
    }

    title: "Other versions"
    preferredWidth: Kirigami.Units.gridUnit * 28
    standardButtons: Kirigami.Dialog.Close
    padding: 0
    onClosed: Roon.muse("discVersionsClear")

    ColumnLayout {
        spacing: 0
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.loading; running: visible }
        Controls.Label {
            Layout.alignment: Qt.AlignHCenter
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !root.loading && (root.dv ? root.dv.status === "notfound" : false)
            text: "This album is unavailable."
            color: Kirigami.Theme.disabledTextColor
        }
        Repeater {
            model: root.rows
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                Layout.fillWidth: true
                onClicked: { const k = modelData.key; root.close(); if (k) Router.go("album", k); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: row.modelData.version || row.modelData.title || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: [row.modelData.tracksText, row.modelData.formatText].filter(s => !!s).join(" · ")
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                    Controls.Label {
                        text: [row.modelData.library ? "Library" : "", row.modelData.onTidal ? "TIDAL" : "", row.modelData.onQobuz ? "Qobuz" : "", row.modelData.onKkbox ? "KKBOX" : ""].filter(s => !!s).join(" · ")
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
            }
        }
    }
}
