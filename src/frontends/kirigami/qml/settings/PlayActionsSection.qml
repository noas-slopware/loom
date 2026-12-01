import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Play actions: one row per kind of thing (Roon's nine, in Roon's order, from loomd's playActions) with a
// "Customize" button that opens the popup for that kind.
ColumnLayout {
    id: root
    spacing: 0
    // Screenshot / deep-link hook: open one of this section's dialogs by name.
    function openDialog(which) {
        if (which === "playactions") customize.openFor("albums");
    }
    function summary(c) {
        const l = c.items || [];
        return l.length === 0 ? "No Play actions available" : l.map(h => PlayActions.label(h)).join(", ");
    }

    FormCard.FormHeader { title: "Play actions" }
    FormCard.FormCard {
        FormCard.FormSectionText { text: "Customize which options are displayed when playing different kinds of content." }
        Repeater {
            model: PlayActions.categories
            delegate: ColumnLayout {
                id: catWrap
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator {}
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    onClicked: customize.openFor(catWrap.modelData.id)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: catWrap.modelData.name; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: root.summary(catWrap.modelData)
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                                wrapMode: Text.Wrap
                            }
                        }
                        Controls.Button { text: "Customize"; onClicked: customize.openFor(catWrap.modelData.id) }
                    }
                }
            }
        }
    }

    PlayActionsCustomizeDialog { id: customize }
}
