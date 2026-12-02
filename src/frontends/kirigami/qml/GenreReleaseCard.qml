import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's release card (New releases for fans of ..., Recommended albums): the artist, the title,
// the date, a source badge and the blurb on the left, the cover on the right. release: an album
// card { key, title, artist, image, date, source, review }.
Kirigami.AbstractCard {
    id: card
    property var release: ({})
    property string dismissList: ""   // the Core's recommendation list: the menu offers "Dismiss from this list"
    property bool wide: true         // false: the cover on top, for a phone-width card

    showClickFeedback: true
    onClicked: if (release.key) Router.go("album", release.key)
    // Right click / long press: the album's own menu (its oid; a card without one gets none).
    ContextTrigger {
        menuKind: "album"
        menuOid: card.release.oid || ""
        menuHint: ({ title: card.release.title || "", subtitle: card.release.artist || "", image: card.release.image || "", albumKey: card.release.key || "", dismissList: card.dismissList })
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: Ui.textGap
            Controls.Label {
                Layout.fillWidth: true
                text: card.release.artist || ""
                elide: Text.ElideRight
                font.weight: Font.DemiBold
            }
            Controls.Label {
                Layout.fillWidth: true
                text: card.release.title || ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: card.release.date || ""
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
            Rectangle {
                visible: card.release.source === "tidal" || card.release.source === "qobuz"
                implicitWidth: badge.implicitWidth + Kirigami.Units.smallSpacing * 2
                implicitHeight: badge.implicitHeight + 2
                radius: height / 2
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.25)
                Controls.Label {
                    id: badge
                    anchors.centerIn: parent
                    text: card.release.source === "qobuz" ? "Qobuz" : "TIDAL"
                    font.pointSize: Ui.smallFont.pointSize
                    font.weight: Font.DemiBold
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !!card.release.review
                text: card.release.review || ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
        }
        CoverImage {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 6.5
            Layout.preferredHeight: Kirigami.Units.gridUnit * 6.5
            Layout.alignment: Qt.AlignVCenter
            imageKey: card.release.image || ""
            requestSize: 300
            radius: Kirigami.Units.cornerRadius * 1.5
        }
    }
}
