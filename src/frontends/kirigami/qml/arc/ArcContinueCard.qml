import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// ARC's Continue Listening on Home: what another zone or device was playing, to go on with here.
Kirigami.AbstractCard {
    id: card
    readonly property var cl: ArcApi.continueListening || ({})
    readonly property int tracksLeft: Math.max(0, (cl.trackIds || []).length - (cl.index || 0))
    visible: Roon.arcMode && ArcApi.continueListening !== null
    showClickFeedback: true
    // What there is to continue is asked for when Home opens, and again for another profile or server.
    function ask() { if (Roon.arcMode && ArcApi.connection.state === "connected") ArcApi.request("continueListening", {}); }
    readonly property string who: (ArcApi.connection.state || "") + "/" + Roon.coreId + "/" + Roon.profileId
    onWhoChanged: Qt.callLater(ask)
    Accessible.name: "Continue listening to " + (cl.title || "")
    onClicked: ArcApi.call("continueFrom")
    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        CoverImage {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 4
            Layout.preferredHeight: Kirigami.Units.gridUnit * 4
            imageKey: card.cl.image || ""
            requestSize: 200
            fallbackIcon: "media-optical-audio"
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Ui.textGap
            Controls.Label { text: "Continue listening"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Kirigami.Heading { Layout.fillWidth: true; level: 3; text: card.cl.title || ""; elide: Text.ElideRight }
            Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: card.cl.subtitle || ""; elide: Text.ElideRight }
            Controls.Label {
                Layout.fillWidth: true
                text: card.tracksLeft + (card.tracksLeft === 1 ? " track" : " tracks") + " left" + (card.cl.zoneName ? " · from " + card.cl.zoneName : "")
                elide: Text.ElideRight
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
        }
        Controls.RoundButton {
            icon.name: "media-playback-start"
            text: "Continue"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: ArcApi.call("continueFrom")
        }
        Controls.ToolButton {
            Layout.alignment: Qt.AlignTop
            icon.name: "dialog-close"
            text: "Dismiss"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            onClicked: ArcApi.call("dismissContinueListening")
        }
    }
}
