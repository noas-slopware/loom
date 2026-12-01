import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A composition as Roon's card: title, "Composed 1741"; detailed adds the form and Roon's blurb
// (two lines), and the composers as links when they are shown. work: { key, title, form, composed,
// description, composers }.
Kirigami.AbstractCard {
    id: card
    property var work: ({})
    property bool detailed: false
    property bool showComposers: false

    showClickFeedback: true
    onPressed: hold.consumed = false
    onClicked: if (!hold.consumed && work.key) Router.go("work", work.key)
    ContextTrigger {
        id: hold
        menuKind: "work"
        menuOid: card.work.oid || ""
        menuHint: ({ title: card.work.title || "", subtitle: card.work.composed || "" })
    }

    contentItem: ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            text: card.work.title || ""
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: card.detailed && text !== ""
            text: card.work.form || ""
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
        }
        CreditLine {
            Layout.fillWidth: true
            visible: card.showComposers && people.length > 0
            people: card.work.composers || []
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            maximumLineCount: 1
            font: Ui.smallFont
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: card.work.composed || ""
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: card.detailed && text !== ""
            text: card.work.description || ""
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
