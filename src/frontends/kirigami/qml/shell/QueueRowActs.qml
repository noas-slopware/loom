import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A queue row's thumbs (Roon Radio's picks: up, and down with the "Tell us why" popup) and its heart. They sit at
// the row's right end, or under its text when the pane is narrow. `pane` is the QueuePane, `rowItem` the row.
RowLayout {
    id: acts
    property var pane
    property var rowItem
    readonly property var r: rowItem.r
    readonly property bool feedback: rowItem.fromRadio && !!pane.ri.supportsFeedback && !rowItem.played && pane.selectedCount === 0
    spacing: 0
    Controls.ToolButton {
        padding: Kirigami.Units.smallSpacing
        visible: acts.feedback
        icon.name: acts.r.thumbsUp ? "rating" : "rating-unrated"
        text: acts.r.thumbsUp ? "Remove thumbs up" : "Thumbs up"
        display: Controls.AbstractButton.IconOnly
        icon.color: acts.rowItem.fg
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        onClicked: Roon.muse("radioThumb", { id: acts.rowItem.qid, up: !acts.r.thumbsUp })
    }
    Controls.ToolButton {
        padding: Kirigami.Units.smallSpacing
        visible: acts.feedback
        icon.name: "dialog-cancel"
        text: "Thumbs down"
        display: Controls.AbstractButton.IconOnly
        icon.color: acts.rowItem.fg
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        onClicked: {
            Roon.muse("radioThumbDown", { id: acts.rowItem.qid });
            if (Router.radioAlerts) Router.radioAlerts.showFeedback(acts.rowItem.qid, acts.r.title);
        }
    }
    Controls.ToolButton {
        padding: Kirigami.Units.smallSpacing
        visible: !!acts.r.trackOid && acts.pane.selectedCount === 0
        icon.name: acts.r.favorite ? "emblem-favorite" : "emblem-favorite-symbolic"
        text: acts.r.favorite ? "Remove from favorites" : "Add to favorites"
        display: Controls.AbstractButton.IconOnly
        icon.color: acts.rowItem.fg
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        onClicked: Roon.trackAction(String(acts.r.trackOid), acts.r.favorite ? "unfavorite" : "favorite")
    }
}
