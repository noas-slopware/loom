import QtQuick
import Loom

// Roon Radio's alerts, stacked where they are placed (queue pane bottom, above the player bar):
// - the thumbs-down feedback popup (component_radio_alert): "Skipped <title>. Tell us why:", the
//   reasons (radioFeedback {id, key}), a dismiss X; it times out (thumbdown_timer);
// - "ADDED TO QUEUE" after a thumbs up on the recommendation (radio_alert.open_queue): the title
//   and an arrow to the queue;
// - with `comingUp`, the bar "Coming up in <n> seconds" with the next pick and its thumbs, and after
//   a few bars Roon's "Disable Roon Radio notifications?" prompt (radioPopups).
Column {
    id: root
    property bool comingUp: false
    property bool suppressBar: false
    signal openQueue
    spacing: Ui.spacingS
    readonly property var radio: Roon.radioInfo || ({})
    readonly property var rec: Roon.radioRecommendation || ({})
    readonly property var item: rec.item || null
    readonly property var popups: Roon.radioPopups || ({})
    readonly property var qi: Roon.queueInfo || ({})
    readonly property var zone: Roon.currentZone
    // The feedback popup's item ({id, title}); "" hides it. `more` opens "This doesn't fit".
    property var skipped: null
    property bool more: false
    property string added: ""
    function thumbDown(it) {
        if (!it || !it.id) return;
        if (!radio.supportsFeedback) return;
        skipped = it;
        more = false;
        feedbackTimer.restart();
    }
    // The radioPopups setting is one map: send it whole with the change.
    function setPopups(change) {
        const m = { count: popups.count || 0, hideRadioPopup: !!popups.hideRadioPopup, hideDisablePopup: !!popups.hideDisablePopup };
        Roon.muse("setSetting", { key: "radioPopups", value: Object.assign(m, change) });
    }
    function addedToQueue(title) { added = title || ""; addedTimer.restart(); }
    Timer { id: feedbackTimer; interval: 15000; onTriggered: root.skipped = null }
    Timer { id: addedTimer; interval: 4000; onTriggered: root.added = "" }

    // ---- the "Coming up" bar ------------------------------------------------------------------
    // Roon: radio on, not a live radio channel, loop off, the queue nearly done, notifications on.
    readonly property int secondsLeft: Math.max(0, Math.round((qi.lengthSecondsRemaining || 0) - (Roon.position || 0)))
    property bool barDismissed: false
    property bool barCounted: false
    readonly property bool barDue: comingUp && !suppressBar && !!radio.auto && zone.mode !== "Channel" && (!zone.loop || zone.loop === "disabled")
                                    && !!item && !rec.loading && secondsLeft > 0 && secondsLeft <= 30 && !popups.hideRadioPopup
    readonly property bool showBar: barDue && !barDismissed
    onShowBarChanged: if (showBar && !barCounted) { barCounted = true; root.setPopups({ count: (popups.count || 0) + 1 }); }
    onBarDueChanged: if (!barDue) { barDismissed = false; barCounted = false; }
    // The recommendation is only built while someone shows it.
    onComingUpChanged: if (comingUp) Roon.muse("radioRecommendation", { on: true })

    component Card: Rectangle {
        width: Math.min(root.width, 420)
        radius: Theme.radius("l")
        color: Theme.inverseSurface
        anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    }

    Card {
        visible: !!root.skipped
        height: fbCol.implicitHeight + Ui.spacingM * 2
        Column {
            id: fbCol
            anchors.fill: parent
            anchors.margins: Ui.spacingM
            spacing: 2
            Row {
                width: parent.width
                StyledText {
                    width: parent.width - 32
                    textFormat: Text.StyledText
                    text: "Skipped <b>" + ((root.skipped && (root.skipped.workTitle || root.skipped.title)) || "") + "</b>. Tell us why:"
                    color: Theme.inverseOnSurface
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    anchors.verticalCenter: parent.verticalCenter
                }
                DIconButton { icon: "close"; buttonSize: 32; iconColor: Theme.inverseOnSurface; tooltip: "Dismiss"; onClicked: { feedbackTimer.stop(); root.skipped = null; } }
            }
            Repeater {
                model: root.more ? [["Not related", "bad_for_seed"], ["Bad for radio", "bad_for_radio"], ["Holiday music", "holiday"]]
                                 : [["I don't like this track", "dislike"], ["I don't want to hear this right now", "not_right_now"], ["This doesn't fit", ""]]
                delegate: LinkText {
                    required property var modelData
                    text: modelData[0]
                    color: Theme.inversePrimary
                    topPadding: Ui.spacingXS
                    onActivated: {
                        if (modelData[1] === "") { root.more = true; feedbackTimer.restart(); return; }
                        Roon.muse("radioFeedback", { id: root.skipped.id, key: modelData[1] });
                        root.skipped = null;
                    }
                }
            }
        }
    }
    Card {
        visible: root.added !== ""
        height: 56
        Row {
            anchors.fill: parent
            anchors.margins: Ui.spacingM
            spacing: Ui.spacingM
            DIcon { name: "queue_music"; color: Theme.inverseOnSurface; anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 24 - 40 - Ui.spacingM * 2
                anchors.verticalCenter: parent.verticalCenter
                StyledText { text: "ADDED TO QUEUE"; color: Theme.inverseOnSurface; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: root.added; color: Theme.inverseOnSurface }
            }
            DIconButton { icon: "arrow_forward"; iconColor: Theme.inverseOnSurface; tooltip: "Queue"; anchors.verticalCenter: parent.verticalCenter; onClicked: { root.added = ""; root.openQueue(); } }
        }
    }
    Card {
        visible: root.showBar
        height: 64
        color: Theme.surfaceContainerHighest
        Row {
            anchors.fill: parent
            anchors.margins: Ui.spacingS
            spacing: Ui.spacingM
            CoverArt { width: 48; height: 48; imageKey: root.item ? root.item.image || "" : ""; radius: Theme.radius("s"); anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 48 - 32 * 3 - Ui.spacingM * 4
                anchors.verticalCenter: parent.verticalCenter
                StyledText { text: "Coming up in " + root.secondsLeft + " seconds"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: root.item ? (root.item.workTitle || root.item.title) : ""; font.weight: Ui.fontWeightBold }
                StyledText { width: parent.width; text: root.item ? root.item.artist || "" : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
            DIconButton { icon: "thumb_up"; buttonSize: 32; tooltip: "Add to queue"; anchors.verticalCenter: parent.verticalCenter; onClicked: { const t = root.item.workTitle || root.item.title; Roon.muse("radioAddToQueue", { id: root.item.id }); root.addedToQueue(t); } }
            DIconButton { icon: "thumb_down"; buttonSize: 32; tooltip: "Pick another"; anchors.verticalCenter: parent.verticalCenter; onClicked: { const it = root.item; Roon.muse("radioPickAnother", { id: it.id }); root.thumbDown(it); } }
            DIconButton { icon: "close"; buttonSize: 32; tooltip: "Dismiss"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.barDismissed = true }
        }
    }
    // After a few bars: Roon asks once whether to keep them.
    Card {
        visible: root.showBar && (root.popups.count || 0) >= 3 && !root.popups.hideDisablePopup
        height: disCol.implicitHeight + Ui.spacingM * 2
        color: Theme.surfaceContainerHighest
        Column {
            id: disCol
            anchors.fill: parent
            anchors.margins: Ui.spacingM
            spacing: Ui.spacingXS
            Row {
                width: parent.width
                StyledText { width: parent.width - 32; text: "Disable Roon Radio notifications? You can turn them back on in Settings > Setup."; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
                DIconButton { icon: "close"; buttonSize: 32; tooltip: "Dismiss"; onClicked: root.setPopups({ hideDisablePopup: true }) }
            }
            LinkText { text: "Disable Roon Radio notifications"; color: Theme.primary; onActivated: root.setPopups({ hideRadioPopup: true }) }
            LinkText { text: "Keep notifications enabled"; color: Theme.primary; onActivated: root.setPopups({ hideDisablePopup: true }) }
        }
    }
}
