import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Year On Record: Roon's yearly recap as a story over the whole window, one page at a time (Roon.yearOnRecord, loomd's
// yearOnRecordOpen / Close). Back, Continue, the arrow keys and a finger's swipe turn the pages, Esc closes it. Nothing
// moves by itself: turning a page is the only animation.
Controls.Popup {
    id: story
    readonly property var rec: Roon.yearOnRecord || ({})
    readonly property string status: String(rec.status || "loading")
    property var pages: []                 // the pages this version knows, kept while only a button's state changes
    property string pagesKey: ""
    property int index: 0
    property alias cards: cardDialog
    readonly property int count: pages.length + 1
    readonly property bool showing: status === "ok" && pages.length > 0
    readonly property bool last: index === count - 1
    readonly property bool wide: width >= 760
    readonly property YearStyle look: last ? endStyle : view.st

    function start() {
        index = 0;
        finale.all = false;
        Roon.muse("yearOnRecordOpen");
        open();
    }
    function turn(by) {
        const to = Math.max(0, Math.min(count - 1, index + by));
        if (!showing || to === index)
            return;
        index = to;
        flick.contentY = 0;
        if (Kirigami.Units.longDuration > 1) {
            turning.from = by * Kirigami.Units.gridUnit * 4;
            arrive.restart();
        }
    }
    // Screenshot hooks (Main.qml "year-..."): what = a page number, "all", "card" or "feed" (of page n).
    function shot(what, n) {
        if (what === "card" || what === "feed") {
            index = count - 1;
            cardDialog.feed = what === "feed";
            shareCard(n - 1);
        } else if (what === "all") {
            index = count - 1;
            finale.all = true;
        } else {
            index = Math.max(0, Math.min(count - 1, Number(what) - 1));
        }
    }
    function shareCard(i) { if (pages[i]) cardDialog.openFor(pages[i], rec.year || 0); }
    function readPages() {
        const all = (rec.pages || []).filter(p => view.kinds[p.kind] !== undefined);
        const key = JSON.stringify(all);
        if (key === pagesKey)
            return;
        pagesKey = key;
        pages = all;
        index = Math.min(index, all.length);
    }
    onRecChanged: readPages()
    Component.onCompleted: readPages()

    parent: Controls.Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    dim: false
    focus: true
    closePolicy: Controls.Popup.CloseOnEscape
    onOpened: {
        page.forceActiveFocus();
        startMusic();
    }
    // The music starts with the story and gives way on the last page (loomd fades it), where the cards are shared.
    readonly property bool sharing: showing && last
    function startMusic() {
        if (opened && showing && !(Router.window && Router.window.shotRun))
            music.call({ action: "start" });
    }
    onShowingChanged: startMusic()
    onSharingChanged: if (opened) music.call({ sharing: sharing })
    onClosed: Roon.muse("yearOnRecordClose")
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Kirigami.Units.longDuration } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Kirigami.Units.longDuration } }

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
        Rectangle {
            anchors.fill: parent
            visible: story.showing
            gradient: Gradient {
                GradientStop { position: 0; color: story.look.topTint }
                GradientStop { position: 1; color: story.look.bottomTint }
            }
        }
    }

    contentItem: Item {
        id: page
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space && !event.isAutoRepeat && music.visible) {
                music.toggle();
                event.accepted = true;
                return;
            }
            const by = event.key === Qt.Key_Right || event.key === Qt.Key_PageDown ? 1 : event.key === Qt.Key_Left || event.key === Qt.Key_PageUp ? -1 : 0;
            if (!by || event.modifiers & ~Qt.KeypadModifier)
                return;
            story.turn(by);
            event.accepted = true;
        }

        // ---- where we are, and the way out
        RowLayout {
            id: head
            anchors { top: parent.top; left: parent.left; right: parent.right; margins: Kirigami.Units.largeSpacing }
            anchors.leftMargin: Kirigami.Units.gridUnit
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                visible: story.showing
                text: (story.index + 1) + " / " + story.count
                font.weight: Font.DemiBold
                color: story.look.dim
            }
            Row {
                id: ticks
                visible: story.showing
                Layout.fillWidth: true
                readonly property real gap: 4
                spacing: gap
                Repeater {
                    model: story.count
                    delegate: Rectangle {
                        required property int index
                        width: Math.max(0, ticks.width - (story.count - 1) * ticks.gap) / story.count
                        height: 4
                        radius: 2
                        color: index <= story.index ? story.look.accent : story.look.faint
                    }
                }
            }
            Item { visible: !story.showing; Layout.fillWidth: true }
            YearMusic { id: music; look: story.look; z: 1; onDone: page.forceActiveFocus() }
            Controls.ToolButton {
                Layout.preferredHeight: Math.max(implicitHeight, music.implicitHeight)   // the same head with and without music
                icon.name: "window-close"
                text: "Close"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: story.close()
            }
        }

        // ---- the page
        Item {
            id: stage
            anchors { top: head.bottom; bottom: foot.top; left: parent.left; right: parent.right }
            anchors.bottomMargin: Kirigami.Units.largeSpacing
            clip: true
            visible: story.showing
            // Everything on a page is a multiple of k: the window's size, and the text size the user has set.
            readonly property real scaleK: Kirigami.Units.gridUnit / 18
            readonly property real k: scaleK * (story.wide ? Math.max(0.78, Math.min(1.8, Math.min(width / 1340, height / 740)))
                                                           : Math.max(0.85, Math.min(1.4, width / 412)))
            readonly property real margin: Math.round((story.wide ? 48 : 20) * k)
            readonly property real pageWidth: Math.min(width - 2 * margin, (story.wide ? 1180 : 620) * k)

            TapHandler { enabled: music.editing; onTapped: page.forceActiveFocus() }
            DragHandler {
                id: drag
                target: null
                acceptedDevices: PointerDevice.TouchScreen
                yAxis.enabled: false
                xAxis.enabled: true
                onActiveTranslationChanged: {
                    if (!active)
                        return;
                    const x = activeTranslation.x;
                    const atEnd = (x > 0 && story.index === 0) || (x < 0 && story.last);
                    sheet.x = atEnd ? x / 5 : x;
                    drag.moved = x;
                }
                property real moved: 0
                onActiveChanged: {
                    if (active) {
                        arrive.stop();
                        moved = 0;
                        return;
                    }
                    const by = moved < -stage.width * 0.16 ? 1 : moved > stage.width * 0.16 ? -1 : 0;
                    const before = story.index;
                    if (by)
                        story.turn(by);
                    if (story.index === before) {
                        sheet.opacity = 1;
                        back.restart();
                    } else if (!arrive.running) {
                        sheet.x = 0;
                    }
                }
            }
            Item {
                id: sheet
                width: stage.width
                height: stage.height
                NumberAnimation { id: back; target: sheet; property: "x"; to: 0; duration: Kirigami.Units.shortDuration; easing.type: Easing.OutCubic }
                ParallelAnimation {
                    id: arrive
                    NumberAnimation { id: turning; target: sheet; property: "x"; to: 0; duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.OutCubic }
                    NumberAnimation { target: sheet; property: "opacity"; from: 0; to: 1; duration: Kirigami.Units.longDuration * 1.5; easing.type: Easing.OutCubic }
                }
                Flickable {
                    id: flick
                    anchors.fill: parent
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    readonly property real pad: Math.round((story.wide ? 20 : 14) * stage.k)
                    readonly property real need: story.last ? finale.implicitHeight : view.implicitHeight
                    contentWidth: width
                    contentHeight: Math.max(height, need + 2 * pad)
                    interactive: contentHeight > height
                    Controls.ScrollBar.vertical: Controls.ScrollBar { policy: story.wide ? Controls.ScrollBar.AsNeeded : Controls.ScrollBar.AlwaysOff }
                    Controls.ScrollIndicator.vertical: Controls.ScrollIndicator { visible: !story.wide }

                    YearPage {
                        id: view
                        visible: !story.last
                        x: Math.round((flick.width - width) / 2)
                        y: Math.round((flick.contentHeight - height) / 2)
                        width: stage.pageWidth
                        height: implicitHeight
                        wide: story.wide
                        k: stage.k
                        maxH: flick.height - 2 * flick.pad
                        data_: story.pages[Math.min(story.index, story.pages.length - 1)] || ({})
                    }
                    YearFinale {
                        id: finale
                        visible: story.last
                        x: Math.round((flick.width - width) / 2)
                        y: Math.round((flick.contentHeight - height) / 2)
                        width: stage.pageWidth
                        st: endStyle
                        pages: story.last ? story.pages : []
                        onCardChosen: i => story.shareCard(i)
                    }
                    YearStyle {
                        id: endStyle
                        theme: stage
                        wide: story.wide
                        k: stage.k
                        art: story.pages.length && story.pages[0].albums && story.pages[0].albums.length ? story.pages[0].albums[0].image || "" : ""
                    }
                }
            }
        }

        // ---- loading, still being made, nothing to show, failed
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: Math.min(parent.width - Kirigami.Units.gridUnit * 3, Kirigami.Units.gridUnit * 28)
            visible: !story.showing && story.status !== "loading"
            icon.name: story.status === "error" ? "dialog-warning-symbolic" : story.status === "pending" ? "chronometer-symbolic" : "loom-gift-symbolic"
            text: story.rec.title || "Your Year On Record couldn’t be shown"
            explanation: story.rec.text || ""
            helpfulAction: Kirigami.Action {
                enabled: story.rec.canRetry === true
                icon.name: "view-refresh"
                text: "Try again"
                onTriggered: Roon.muse("yearOnRecordOpen")
            }
        }
        Kirigami.LoadingPlaceholder {
            anchors.centerIn: parent
            visible: !story.showing && story.status === "loading"
            text: "Loading your year…"
        }

        // ---- the page turners
        RowLayout {
            id: foot
            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: Kirigami.Units.gridUnit }
            width: story.wide ? stage.pageWidth : parent.width - 2 * Kirigami.Units.gridUnit
            visible: story.showing
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                visible: story.index > 0
                Layout.fillWidth: !story.wide
                Layout.preferredWidth: story.wide ? implicitWidth : 1
                icon.name: "go-previous"
                text: "Back"
                onClicked: story.turn(-1)
            }
            Item { visible: story.wide; Layout.fillWidth: true }
            Controls.Button {
                id: next
                Layout.fillWidth: !story.wide
                Layout.preferredWidth: story.wide ? implicitWidth : 1
                highlighted: true
                LayoutMirroring.enabled: !story.last      // the arrow points ahead, after the word
                icon.name: story.last ? "dialog-ok-apply" : "go-next"
                text: story.index === 0 ? "See your year" : story.last ? "Done" : "Continue"
                onClicked: story.last ? story.close() : story.turn(1)
            }
        }
    }

    YearCardDialog { id: cardDialog }
}
