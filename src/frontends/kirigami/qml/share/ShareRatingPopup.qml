import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's share_rating_popup: what rating the album card shows. "Editorial rating" (stars, read only), "Your rating"
// (stars you can change here) or "Do not show rating". chosen(mode, value): mode "editorial" | "your" | "none",
// value in half stars 0..10 (what loomd's shareCardGenerate `rating` takes).
SheetDialog {
    id: dlg
    property int editorial: -1
    property int yours: -1
    property string mode: "none"
    signal chosen(string mode, int value)

    function choose(m) {
        mode = m;
        chosen(m, m === "editorial" ? editorial : m === "your" ? Math.max(0, yours) : -1);
        close();
    }

    title: "Share rating"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.ItemDelegate {
            Layout.fillWidth: true
            enabled: dlg.editorial > 0
            highlighted: dlg.mode === "editorial"
            onClicked: dlg.choose("editorial")
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.Label { Layout.fillWidth: true; text: "Editorial rating"; color: parent.parent.enabled ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor }
                StarRating { readOnly: true; value: Math.max(0, dlg.editorial) }
            }
        }
        Controls.ItemDelegate {
            Layout.fillWidth: true
            highlighted: dlg.mode === "your"
            onClicked: dlg.choose("your")
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.Label { Layout.fillWidth: true; text: "Your rating" }
                StarRating {
                    value: Math.max(0, dlg.yours)
                    onRated: stars => { dlg.yours = stars; dlg.choose("your"); }
                }
            }
        }
        Controls.ItemDelegate {
            Layout.fillWidth: true
            highlighted: dlg.mode === "none"
            text: "Do not show rating"
            onClicked: dlg.choose("none")
        }
    }
}
