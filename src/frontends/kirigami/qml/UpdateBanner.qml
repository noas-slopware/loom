import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "needs an update" banner (Home and Discover, HM-40 / HM-55): shown while the Core runs a version
// this client cannot talk to. loomd says so in prop coreVersionMismatch (`active`).
Rectangle {
    id: banner
    readonly property bool needsUpdate: !!(Roon.coreVersionMismatch && Roon.coreVersionMismatch.active)
    visible: needsUpdate
    Layout.fillWidth: true
    implicitHeight: needsUpdate ? row.implicitHeight + Kirigami.Units.largeSpacing * 2 : 0
    radius: Kirigami.Units.cornerRadius * 2
    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.2)
    border.width: 1
    border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.55)

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Icon {
            source: "update-none"
            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Ui.textGap
            Controls.Label {
                text: "LOOM NEEDS AN UPDATE"
                font.weight: Font.Bold
                font.letterSpacing: 1
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "The versions of Roon Server and Loom running are incompatible. This may result in instability or missing features."
            }
        }
        Controls.Button {
            text: "About"
            icon.name: "help-about"
            Layout.alignment: Qt.AlignVCenter
            onClicked: Router.window.go("settings", { section: "about" })
        }
    }
}
