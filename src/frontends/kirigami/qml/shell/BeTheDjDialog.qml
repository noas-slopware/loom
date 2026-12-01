import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Be the DJ" (dialog_mortal_combat): "Music Similar to" + what the radio is seeded with, then the
// next two picks of Roon Radio side by side with "VS" between them. A cover closes the dialog and opens the
// album, the add button puts that pick in the queue (radioAddToQueue), and "Reload suggestions" asks Roon for
// two others (radioPickAnother with both ids, the second one first as Roon sends them). It needs
// radioRecommendation {on}: the dialog asks for it with Router.radioWant while it is open.
SheetDialog {
    id: root
    readonly property var rec: Roon.radioRecommendation || ({})
    readonly property var items: rec.items || []
    readonly property bool ready: items.length >= 2 && !rec.loading
    readonly property string seed: { const r = Roon.radioInfo; return r && r.seed ? r.seed : ""; }

    title: "Be the DJ"
    preferredWidth: Kirigami.Units.gridUnit * 36
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]
    onAboutToShow: Router.radioWant("dj", true)
    onClosed: Router.radioWant("dj", false)

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: 0
            Controls.Label { text: "Music Similar to"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.seed !== ""
                text: root.seed
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
        }

        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !root.ready && !!root.rec.loading; running: visible }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !root.ready && !root.rec.loading
            text: "Roon has no two suggestions yet."
            color: Kirigami.Theme.disabledTextColor
            wrapMode: Text.Wrap
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.ready
            columns: root.sheet ? 1 : 3
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.largeSpacing
            Card { pick: root.items.length > 0 ? root.items[0] : null }
            Controls.Label {
                Layout.alignment: Qt.AlignCenter
                text: "VS"
                font.weight: Font.Bold
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.4
                color: Kirigami.Theme.disabledTextColor
            }
            Card { pick: root.items.length > 1 ? root.items[1] : null }
        }

        Controls.Button {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: root.ready && !!root.rec.reloadable
            flat: true
            icon.name: "view-refresh"
            text: "Reload suggestions"
            onClicked: Roon.muse("radioPickAnother", { ids: [String(root.items[1].id), String(root.items[0].id)] })
        }
    }

    component Card: ColumnLayout {
        id: card
        property var pick: null
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: Kirigami.Units.smallSpacing
        visible: !!pick
        CoverImage {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 11, card.width)
            Layout.preferredHeight: Layout.preferredWidth
            imageKey: card.pick ? (card.pick.image || "") : ""
            requestSize: 400
            radius: Kirigami.Units.cornerRadius
            TapHandler {
                enabled: !!card.pick && !!card.pick.albumKey
                onTapped: { const k = card.pick.albumKey; root.close(); Router.go("album", k); }
            }
            HoverHandler { cursorShape: !!card.pick && !!card.pick.albumKey ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        Controls.Label {
            Layout.fillWidth: true
            text: card.pick ? (card.pick.workTitle || card.pick.title || "") : ""
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            text: card.pick ? (card.pick.artist || "") : ""
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Controls.Button {
            Layout.alignment: Qt.AlignHCenter
            icon.name: "list-add"
            text: "Add to queue"
            onClicked: {
                const t = card.pick.workTitle || card.pick.title;
                Roon.muse("radioAddToQueue", { id: String(card.pick.id) });
                if (Router.radioAlerts) Router.radioAlerts.showAdded(t);
            }
        }
    }
}
