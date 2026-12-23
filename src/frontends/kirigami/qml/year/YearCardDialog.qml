import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One card of the year, to save, copy or post, as a story (9:16) or for a feed (4:5).
SheetDialog {
    id: dlg
    property var page: ({})
    property int year: 0
    property bool feed: false
    readonly property bool narrow: sheet

    function openFor(p, y) {
        page = p;
        year = y;
        open();
    }
    function grab(then) { card.grabToImage(then, Qt.size(card.width, card.height)); }
    function say(text) { if (Router.window) Router.window.showPassiveNotification(text); }
    function save() {
        dlg.grab(res => {
            const path = ShareImage.saveToPictures(res, "Year On Record " + dlg.year + " - " + (dlg.page.eyebrow || "Card"));
            dlg.say(path !== "" ? "Saved to " + path : "Couldn't save the image.");
        });
    }
    function copy() { dlg.grab(res => dlg.say(ShareImage.copy(res) ? "Image copied." : "Couldn't copy the image.")); }
    function post(service) { dlg.grab(res => Router.postCard(service, res, "My Year On Record " + dlg.year)); }

    title: page.eyebrow || "Share"
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    // As high as the window lets it be, so the picture is worth looking at.
    readonly property real room: overlay ? overlay.height : 800
    readonly property real shownHeight: Math.max(Kirigami.Units.gridUnit * 12, narrow ? Math.min(room * 0.85 - Kirigami.Units.gridUnit * 15, 560)
                                                                                     : Math.min(room * 0.9 - Kirigami.Units.gridUnit * 6, 760))
    preferredWidth: narrow ? -1 : Math.ceil(shownHeight * 0.8) + Kirigami.Units.gridUnit * 17

    GridLayout {
        columns: dlg.narrow ? 1 : 2
        columnSpacing: Kirigami.Units.gridUnit * 1.5
        rowSpacing: Kirigami.Units.largeSpacing

        // The frame keeps its size when the format changes.
        Item {
            id: frame
            Layout.fillWidth: dlg.narrow
            Layout.preferredWidth: dlg.narrow ? 1 : Math.ceil(dlg.shownHeight * 0.8)
            Layout.preferredHeight: dlg.shownHeight
            Layout.alignment: Qt.AlignHCenter
            Layout.row: dlg.narrow ? 1 : 0
            Layout.column: 0
            Item {
                anchors.centerIn: parent
                width: card.width * card.scale
                height: card.height * card.scale
                YearCard {
                    id: card
                    page: dlg.page
                    year: dlg.year
                    feed: dlg.feed
                    scale: Math.min(frame.height / height, frame.width / width)
                    transformOrigin: Item.TopLeft
                }
                Rectangle { anchors.fill: parent; anchors.margins: -1; color: "transparent"; border.color: Kirigami.Theme.textColor; border.width: 1; opacity: 0.25 }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            Layout.row: 0
            Layout.column: dlg.narrow ? 0 : 1
            spacing: Kirigami.Units.largeSpacing
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: ["Story 9:16", "Feed 4:5"]
                    delegate: Controls.Button {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        text: modelData
                        checkable: true
                        autoExclusive: true
                        checked: dlg.feed === (index === 1)
                        onClicked: dlg.feed = index === 1
                    }
                }
            }
            Loader { Layout.fillWidth: true; active: !dlg.narrow; visible: active; sourceComponent: actions }
        }
        Loader { Layout.fillWidth: true; Layout.row: 2; Layout.column: 0; active: dlg.narrow; visible: active; sourceComponent: actions }
    }
    Component {
        id: actions
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            enabled: card.ready
            GridLayout {
                Layout.fillWidth: true
                columns: dlg.narrow ? 2 : 1
                uniformCellWidths: true
                columnSpacing: Kirigami.Units.smallSpacing
                rowSpacing: Kirigami.Units.smallSpacing
                Controls.Button { Layout.fillWidth: true; icon.name: "document-save"; text: "Save image"; onClicked: dlg.save() }
                Controls.Button { Layout.fillWidth: true; icon.name: "edit-copy"; text: "Copy image"; onClicked: dlg.copy() }
            }
            ShareSites { Layout.fillWidth: true; onChosen: service => dlg.post(service) }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: !dlg.narrow
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
                text: "Mastodon and Bluesky open with the card on your clipboard, ready to paste into the post."
            }
        }
    }
}
