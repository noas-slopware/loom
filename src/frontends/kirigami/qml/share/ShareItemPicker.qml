import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's filter pickers of the share cards (popup_sharing_artist_album_picker / _credits_picker / _related_picker): a
// list with a "Filter" field. `items` is [{key, title, subtitle, image, round}]; tapping one adds it to the card
// (picked(item)). Albums show cover, title and release date; credits the performer with the relation; related artists
// an avatar and the name.
SheetDialog {
    id: dlg
    property var items: []
    property var skip: []   // keys already on the card
    property string emptyText: "Nothing to add."
    signal picked(var item)

    readonly property var shown: {
        const q = filter.text.trim().toLowerCase();
        return items.filter(it => skip.indexOf(it.key) < 0 && (q === "" || (String(it.title) + " " + String(it.subtitle || "")).toLowerCase().indexOf(q) >= 0));
    }
    function openWith(list, already, heading) {
        items = list || [];
        skip = already || [];
        title = heading;
        filter.text = "";
        open();
    }

    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dlg.close() }
    ]

    ColumnLayout {
        spacing: 0
        Kirigami.SearchField {
            id: filter
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            placeholderText: "Filter"
        }
        Controls.Label {
            visible: dlg.shown.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing * 2
            horizontalAlignment: Text.AlignHCenter
            color: Kirigami.Theme.disabledTextColor
            text: dlg.emptyText
        }
        ListView {
            visible: dlg.shown.length > 0
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 20, contentHeight)
            clip: true
            model: dlg.shown
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                onClicked: { dlg.picked(modelData); dlg.close(); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        visible: !!modelData.round
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Layout.preferredWidth
                        name: modelData.title
                        imageKey: modelData.image || ""
                        requestSize: 120
                    }
                    CoverImage {
                        visible: !modelData.round
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                        Layout.preferredHeight: Layout.preferredWidth
                        imageKey: modelData.image || ""
                        requestSize: 120
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: !!modelData.subtitle; text: modelData.subtitle || ""; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    }
                }
            }
        }
    }
}
