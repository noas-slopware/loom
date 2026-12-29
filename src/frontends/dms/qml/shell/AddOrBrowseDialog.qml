import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's dialog_add_or_browse (radiobrowser.broo:1503): "Live Radio browser" or "Manually add station".
LoomDialog {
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
        height: chCol.implicitHeight + Style.spacingL * 2
        onClicked: { root.close(); ch.picked(); }
        DIcon { id: chIcon; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: ch.icon; color: Style.primary }
        Column {
            id: chCol
            anchors.left: chIcon.right; anchors.leftMargin: Style.spacingL; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: ch.title; font.pixelSize: Style.fontSizeLarge }
            LineText { width: parent.width; text: ch.text; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }
    Choice { first: true; icon: "radio"; title: "Live Radio browser"; text: "Browse hundreds of stations in the Live Radio browser."; onPicked: root.browse() }
    Choice { last: true; icon: "add_link"; title: "Manually add station"; text: "Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations."; onPicked: root.manual() }
    buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
}
