import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's artist chooser popups: `album_performers_menu` (the artists to pick from when one button stands for several) and
// `menu_track_credits` (sections "Composers", "Conductors", "Performers", "Ensembles", each a list of names). Tapping a name
// closes the popup and goes to that artist. sections: [{title, people: [{key, oid?, name}]}]; a section without a title
// is a plain list.
SheetPopup {
    id: root
    property var sections: []
    readonly property var shown: (sections || []).filter(s => (s.people || []).length > 0)

    padding: 0
    anchors.centerIn: sheet ? undefined : overlay
    closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside

    contentItem: ListView {
        id: list
        implicitWidth: Kirigami.Units.gridUnit * 16
        implicitHeight: Math.min(Kirigami.Units.gridUnit * 28, contentHeight)
        clip: true
        model: root.shown
        delegate: ColumnLayout {
            id: sec
            required property var modelData
            width: ListView.view.width
            spacing: 0
            Controls.Label {
                visible: !!sec.modelData.title
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                text: sec.modelData.title || ""
                font.weight: Font.DemiBold
                color: Kirigami.Theme.disabledTextColor
            }
            Repeater {
                model: sec.modelData.people || []
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name || ""
                    enabled: !!modelData.key
                    onClicked: { const k = modelData.key; root.close(); if (k) Router.go("artist", k); }
                }
            }
        }
    }
}
