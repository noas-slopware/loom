import QtQuick
import Loom

// Roon Radio's thumbs-down popup (docs: "Roon Radio feedback"): the reasons Roon offers, sent as
// radioFeedback {id, key} for the queue row `itemId`. Only meant for radio items while
// radioInfo.supportsFeedback; the daemon answers with the "Got it!" message.
ActionMenu {
    id: root
    property string itemId
    items: [
        { text: "I don't like this track", icon: "thumb_down", action: "dislike" },
        { text: "I don't want to hear this right now", icon: "schedule", action: "not_right_now" },
        { separator: true },
        { header: true, text: "This doesn't fit" },
        { text: "Not related", action: "bad_for_seed" },
        { text: "Bad for radio", action: "bad_for_radio" },
        { text: "Holiday music", action: "holiday" }
    ]
    onTriggered: a => Roon.muse("radioFeedback", { id: root.itemId, key: a })
}
