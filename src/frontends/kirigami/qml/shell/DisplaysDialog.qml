import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Displays from the volume popup: the same list as Settings > Displays (DisplaysSection).
Kirigami.Dialog {
    id: root
    title: "Displays"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() } ]
    // Built while open.
    Controls.ScrollView {
        id: scroll
        implicitHeight: Kirigami.Units.gridUnit * 30
        contentWidth: availableWidth
        Loader {
            width: scroll.availableWidth
            active: root.visible
            sourceComponent: DisplaysSection {}
        }
    }
}
