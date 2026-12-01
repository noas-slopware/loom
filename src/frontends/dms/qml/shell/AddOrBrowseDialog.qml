import QtQuick
import Loom

// Roon's dialog_add_or_browse (radiobrowser.broo:1503): "Live Radio browser" or "Manually add station".
DDialog {
    id: root
    signal browse
    signal manual
    heading: "Add station"
    bodySpacing: 2
    component Choice: ListRow {
        id: ch
        property string title
        property string text
        property string icon
        signal picked
        width: root.availableWidth
        height: chCol.implicitHeight + Ui.spacingL * 2
        onClicked: { root.close(); ch.picked(); }
        DIcon { id: chIcon; anchors.verticalCenter: parent.verticalCenter; name: ch.icon; color: Theme.primary }
        Column {
            id: chCol
            anchors.left: chIcon.right; anchors.leftMargin: Ui.spacingL; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: ch.title; font.pixelSize: Ui.fontSizeLarge }
            StyledText { width: parent.width; text: ch.text; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }
    Choice { first: true; icon: "radio"; title: "Live Radio browser"; text: "Browse hundreds of stations in the Live Radio browser."; onPicked: root.browse() }
    Choice { last: true; icon: "add_link"; title: "Manually add station"; text: "Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations."; onPicked: root.manual() }
    buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
}
