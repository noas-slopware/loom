import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's Customize album display: a preview tile that follows the switches, and the eight switches
// (each saves at once).
SheetDialog {
    id: root
    readonly property bool narrow: Kirigami.Units.gridUnit * 38 > (Router.window ? Router.window.width : 1000)
    readonly property bool kkboxSignedIn: (Roon.serviceLogins || []).some(s => s.id === "kkbox" && s.signedIn)
    readonly property string previewDetail: {
        const p = [];
        if (Roon.prefs.albumFormat) p.push("FLAC 48/24");
        if (Roon.prefs.albumLoudness) p.push("∫ 6");
        if (Roon.prefs.albumVersion) p.push("Album version");
        return p.join(" | ");
    }

    title: "Customize album display"
    preferredWidth: Kirigami.Units.gridUnit * 38
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    GridLayout {
        columns: root.narrow ? 1 : 2
        columnSpacing: Kirigami.Units.gridUnit
        rowSpacing: Kirigami.Units.largeSpacing

        Rectangle {
            Layout.alignment: Qt.AlignHCenter | Qt.AlignTop
            Layout.preferredWidth: Kirigami.Units.gridUnit * 11
            implicitHeight: preview.implicitHeight + Kirigami.Units.largeSpacing * 2
            radius: Kirigami.Units.cornerRadius * 2
            color: Kirigami.Theme.alternateBackgroundColor
            AlbumCell {
                id: preview
                x: Kirigami.Units.largeSpacing
                y: Kirigami.Units.largeSpacing
                width: parent.width - Kirigami.Units.largeSpacing * 2
                title: "Album name"
                subtitle: "Artist name"
                detail: root.previewDetail
                compilation: true
                explicitContent: true
                tidal: true
                inLibrary: true
                rating: 7
                isPick: true
            }
        }
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Repeater {
                // Roon's switches. Seven badges are on unless Roon's file says "hide", the rest off unless "true" (docs: prefs).
                // KKBOX only while KKBOX is signed in.
                model: [
                    { key: "albumFormat", label: "Show album format", on: !!Roon.prefs.albumFormat },
                    { key: "albumLoudness", label: "Show album dynamic range", on: !!Roon.prefs.albumLoudness },
                    { key: "albumCompilation", label: "Show compilation badge", on: !!Roon.prefs.albumCompilation },
                    { key: "albumExplicit", label: "Show explicit badge", on: Roon.prefs.albumExplicit !== false },
                    { key: "albumTidal", label: "Show TIDAL badge", on: Roon.prefs.albumTidal !== false },
                    { key: "albumQobuz", label: "Show Qobuz badge", on: Roon.prefs.albumQobuz !== false },
                    { key: "albumKkbox", label: "Show KKBOX badge", on: Roon.prefs.albumKkbox !== false, show: root.kkboxSignedIn },
                    { key: "albumNugs", label: "Show nugs badge", on: Roon.prefs.albumNugs !== false },
                    { key: "albumMqa", label: "Show MQA badge", on: !!Roon.prefs.albumMqa },
                    { key: "albumPick", label: "Show album pick badge", on: !!Roon.prefs.albumPick },
                    { key: "albumInLibrary", label: "Show \"in library\" badge", on: Roon.prefs.albumInLibrary !== false },
                    { key: "albumListenLater", label: "Show album listen later badge", on: Roon.prefs.albumListenLater !== false },
                    { key: "albumFavorite", label: "Show album favorite badge", on: Roon.prefs.albumFavorite !== false },
                    { key: "albumBanned", label: "Show album banned badge", on: Roon.prefs.albumBanned !== false, show: !!(Roon.libraryStatus || {}).supportsGlobalBans },   // Roon: only with supports_global_bans
                    { key: "albumLive", label: "Show live badge", on: !!Roon.prefs.albumLive },
                    { key: "albumBootleg", label: "Show bootleg badge", on: !!Roon.prefs.albumBootleg },
                    { key: "albumVersion", label: "Show album version", on: !!Roon.prefs.albumVersion },
                    { key: "albumRating", label: "Show album rating", on: !!Roon.prefs.albumRating }
                ]
                delegate: FormCard.FormSwitchDelegate {
                    required property var modelData
                    visible: modelData.show !== false
                    text: modelData.label
                    checked: modelData.on
                    onToggled: Roon.setPref(modelData.key, checked)
                }
            }
        }
    }
}
