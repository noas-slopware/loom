import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon Radio's notices, stacked over the player bar (Roon's `radiostuff` and its popups):
//  * "Coming up in <n> seconds": the next pick with its cover, thumbs up (add to queue) and thumbs down
//    (pick another), a dismiss X. It shows when Roon Radio is on, the zone is not a live radio channel, loop
//    is off and the queue runs out within 30 seconds; never on Now Playing or the queue of a phone.
//  * "ADDED TO QUEUE" after a thumbs up, with an arrow that opens the queue.
//  * "Skipped <title>. Tell us why:" after a thumbs down (the track's, the card's or the bar's), with the
//    reasons of Roon's `radioFeedback`; it goes away by itself.
//  * After a few bars: "Disable Roon Radio notifications?" with its two links.
// This item also owns `radioRecommendation {on}`: it is on while anything in Router.radioWants needs the pick
// (the bar, the queue's card, Be the DJ), so no one switches it off for the others.
// Router.radioAlerts is this item: the queue and Now Playing call showFeedback / showAdded on it.
Item {
    id: root
    readonly property var ri: Roon.radioInfo || ({})
    readonly property var qi: Roon.queueInfo || ({})
    readonly property var rec: Roon.radioRecommendation || ({})
    readonly property var popups: Roon.radioPopups || ({})
    readonly property var item: rec.item || null
    readonly property bool compact: Router.window ? Router.window.compact : false
    readonly property bool onNpOrQueue: compact && Router.window && (Router.window.nowPlayingOpen)
    readonly property real remaining: (Number(qi.lengthSecondsRemaining) || 0) - (Number(Roon.position) || 0)
    readonly property bool loopOff: (Roon.currentZone.loop || "disabled") === "disabled"
    readonly property bool candidate: !!(ri.auto || ri.running) && !ri.channel && !qi.liveRadio && loopOff
                                      && !popups.hideRadioPopup && Roon.prefs.radioNotifications !== false
    readonly property bool soon: remaining > 0 && remaining <= 30
    property var dismissed: ({})
    property bool promptDismissed: false
    readonly property bool barShown: candidate && soon && !!item && !rec.loading && !dismissed[String(item.id)] && !onNpOrQueue
    readonly property bool askPrompt: (Number(popups.count) || 0) >= 3 && !popups.hideDisablePopup && !popups.hideRadioPopup && !promptDismissed
    property bool forceBar: false          // screenshot hook

    // ---- radioRecommendation {on}
    readonly property bool wanted: Object.keys(Router.radioWants).length > 0
    property bool sentOn: false
    onWantedChanged: sync()
    function sync() {
        if (wanted === sentOn)
            return;
        sentOn = wanted;
        Roon.muse("radioRecommendation", { on: wanted });
    }
    onCandidateChanged: Router.radioWant("bar", candidate && soon)
    onSoonChanged: Router.radioWant("bar", candidate && soon)
    Component.onCompleted: { Router.radioAlerts = root; Router.radioWant("bar", candidate && soon); sync(); }
    Component.onDestruction: { if (Router.radioAlerts === root) Router.radioAlerts = null; }

    // ---- the bar counts as one popup each time a new pick shows
    property string countedFor: ""
    onBarShownChanged: {
        if (!barShown || !item || countedFor === String(item.id))
            return;
        countedFor = String(item.id);
        setPopups({ count: (Number(popups.count) || 0) + 1 });
    }
    function setPopups(patch) {
        const m = Object.assign({ count: 0, hideRadioPopup: false, hideDisablePopup: false }, popups, patch);
        Roon.muse("setSetting", { key: "radioPopups", value: { count: Math.round(Number(m.count) || 0), hideRadioPopup: !!m.hideRadioPopup, hideDisablePopup: !!m.hideDisablePopup } });
    }

    // ---- popups other parts of the app raise
    property string fbId: ""
    property string fbTitle: ""
    property bool fbMore: false
    property string addedTitle: ""
    function showFeedback(id, title) {
        fbId = String(id);
        fbTitle = title || "";
        fbMore = false;
        fbTimer.restart();
    }
    function hideFeedback() { fbId = ""; fbTimer.stop(); }
    function sendFeedback(key) {
        if (fbId !== "")
            Roon.muse("radioFeedback", { id: fbId, key: key });
        hideFeedback();
    }
    function showAdded(title) { addedTitle = title || ""; addedTimer.restart(); }
    Timer { id: fbTimer; interval: 20000; onTriggered: root.hideFeedback() }
    Timer { id: addedTimer; interval: 6000; onTriggered: root.addedTitle = "" }
    function openQueue() {
        if (Router.window)
            Router.window.toggleQueue();
    }
    // Screenshot hooks (Now Playing page functions call these).
    function shotBar() { forceBar = true; }

    readonly property bool barVisible: barShown || (forceBar && !!item)
    readonly property bool anything: barVisible || addedTitle !== "" || fbId !== "" || (askPrompt && (barShown || forceBar))
    visible: anything
    implicitHeight: anything ? stack.implicitHeight : 0
    height: implicitHeight

    ColumnLayout {
        id: stack
        width: parent.width
        spacing: 0

        // "Disable Roon Radio notifications?"
        Bar {
            visible: root.askPrompt && (root.barShown || root.forceBar)
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon { source: "notifications"; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "Disable Roon Radio notifications?"
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "You can turn them back on in Settings > Setup."
                        wrapMode: Text.Wrap
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Button { flat: true; text: "Disable Roon Radio notifications"; onClicked: root.setPopups({ hideRadioPopup: true }) }
                        Controls.Button { flat: true; text: "Keep notifications enabled"; onClicked: root.setPopups({ hideDisablePopup: true }) }
                    }
                }
                Controls.ToolButton {
                    Layout.alignment: Qt.AlignTop
                    icon.name: "window-close"
                    text: "Dismiss"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: root.promptDismissed = true
                }
            }
        }

        // "Coming up in <n> seconds"
        Bar {
            visible: root.barVisible && !(root.askPrompt && (root.barShown || root.forceBar))
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                    imageKey: root.item ? (root.item.image || "") : ""
                    requestSize: 120
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "Coming up in " + Math.max(1, Math.ceil(root.remaining > 0 ? root.remaining : 30)) + " seconds"
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.item ? (root.item.workTitle || root.item.title || "") : ""
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.item ? (root.item.artist || "") : ""
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                }
                Controls.ToolButton {
                    icon.name: "love"
                    text: "Add to queue"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: {
                        if (!root.item) return;
                        Roon.muse("radioAddToQueue", { id: String(root.item.id) });
                        root.showAdded(root.item.workTitle || root.item.title);
                        root.dismiss();
                    }
                }
                Controls.ToolButton {
                    icon.name: "dialog-cancel"
                    text: "Pick another"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: {
                        if (!root.item) return;
                        const id = String(root.item.id), t = root.item.workTitle || root.item.title;
                        Roon.muse("radioPickAnother", { id: id });
                        root.showFeedback(id, t);
                        root.dismiss();
                    }
                }
                Controls.ToolButton {
                    icon.name: "window-close"
                    text: "Dismiss"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: root.dismiss()
                }
            }
        }

        // "ADDED TO QUEUE"
        Bar {
            visible: root.addedTitle !== ""
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon { source: "media-playlist-append"; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { text: "ADDED TO QUEUE"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { Layout.fillWidth: true; text: root.addedTitle; elide: Text.ElideRight }
                }
                Controls.ToolButton {
                    icon.name: "go-next"
                    text: "Go to queue"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: { root.addedTitle = ""; root.openQueue(); }
                }
            }
        }

        // "Skipped <title>. Tell us why:"
        Bar {
            visible: root.fbId !== ""
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    // The title in medium weight, as Roon's `12-medium` run.
                    textFormat: Text.StyledText
                    text: "Skipped <b>" + String(root.fbTitle).replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</b>. Tell us why:"
                    wrapMode: Text.Wrap
                }
                Controls.ToolButton {
                    Layout.alignment: Qt.AlignTop
                    icon.name: "window-close"
                    text: "Dismiss"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: root.hideFeedback()
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { text: "I don't like this track"; onClicked: root.sendFeedback("dislike") }
                Controls.Button { text: "I don't want to hear this right now"; onClicked: root.sendFeedback("not_right_now") }
                Controls.Button { text: "This doesn't fit"; checkable: true; checked: root.fbMore; onClicked: root.fbMore = !root.fbMore }
            }
            Flow {
                Layout.fillWidth: true
                visible: root.fbMore
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { flat: true; text: "Not related"; onClicked: root.sendFeedback("bad_for_seed") }
                Controls.Button { flat: true; text: "Bad for radio"; onClicked: root.sendFeedback("bad_for_radio") }
                Controls.Button { flat: true; text: "Holiday music"; onClicked: root.sendFeedback("holiday") }
            }
        }
    }

    function dismiss() {
        if (!item) { forceBar = false; return; }
        const d = Object.assign({}, dismissed);
        d[String(item.id)] = true;
        dismissed = d;
        forceBar = false;
    }

    // One strip of the stack: a surface with a top separator and room for a column of content.
    component Bar: Item {
        default property alias content: col.data
        Layout.fillWidth: true
        implicitHeight: col.implicitHeight + Kirigami.Units.largeSpacing * 2 + 1
        Rectangle {
            anchors.fill: parent
            color: Kirigami.Theme.backgroundColor
        }
        Kirigami.Separator { anchors.top: parent.top; width: parent.width }
        ColumnLayout {
            id: col
            anchors.fill: parent
            anchors.topMargin: Kirigami.Units.largeSpacing + 1
            anchors.bottomMargin: Kirigami.Units.largeSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            anchors.rightMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
        }
    }
}
