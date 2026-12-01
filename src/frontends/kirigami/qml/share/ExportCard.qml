import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One card of Roon's export dialog (Folder, Soundiiz, Excel): a title, what it does (rich text, so Soundiiz can
// link to its site), a result line, and one action link.
Kirigami.AbstractCard {
    id: card
    property string heading
    property string description
    property string actionText
    property string actionIcon: "document-save"
    property bool busy: false
    property string resultText
    property bool resultIsError: false
    signal triggered()
    signal linkClicked(string link)

    Layout.fillWidth: true
    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { Layout.fillWidth: true; level: 4; text: card.heading }
        Controls.Label {
            Layout.fillWidth: true
            text: card.description
            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            linkColor: Kirigami.Theme.linkColor
            onLinkActivated: link => card.linkClicked(link)
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: card.busy || card.resultText !== ""
            spacing: Kirigami.Units.smallSpacing
            Controls.BusyIndicator { visible: card.busy; running: visible; Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium }
            Controls.Label {
                Layout.fillWidth: true
                text: card.resultText
                wrapMode: Text.WrapAnywhere
                color: card.resultIsError ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            }
        }
        Controls.Button {
            Layout.alignment: Qt.AlignLeft
            flat: true
            text: card.actionText
            icon.name: card.actionIcon
            enabled: !card.busy
            onClicked: card.triggered()
        }
    }
}
