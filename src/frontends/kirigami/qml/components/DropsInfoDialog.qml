import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Drops info dialog (`dialog_drops_info`, DT-80), opened from "Shared by: ..." and from "Contribute Essentials". It has no
// Core call: the Drops logo, what Drops is, "Share the part that hits." and a Close button. Roon's two
// origins differ only in analytics. Roon's "Get Drops" store link is not offered.
SheetDialog {
    id: root
    property string mode: "shared"          // shared | contribute

    title: ""
    showCloseButton: false
    standardButtons: Kirigami.Dialog.NoButton
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing * 2

    ColumnLayout {
        implicitWidth: Kirigami.Units.gridUnit * 22
        spacing: Kirigami.Units.largeSpacing
        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 4
            Layout.preferredHeight: Layout.preferredWidth
            radius: width * 0.28
            color: Kirigami.Theme.highlightColor
            Kirigami.Icon {
                anchors.centerIn: parent
                width: parent.width * 0.55
                height: width
                source: "audio-headphones"
                color: Kirigami.Theme.highlightedTextColor
                isMask: true
            }
        }
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 2
            horizontalAlignment: Text.AlignHCenter
            text: "Drops"
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it."
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: "Make your own Drops, save finds to collections, and follow people whose taste you love."
        }
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 3
            horizontalAlignment: Text.AlignHCenter
            text: "Share the part that hits."
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                text: "Close"
                flat: true
                onClicked: root.close()
            }
        }
    }
}
