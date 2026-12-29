import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// Year On Record: Roon's yearly recap as a full-window story, one page at a time, then the list of cards to share.
// loomd keeps the data while it is open (yearOnRecordOpen / yearOnRecordClose, prop yearOnRecord). A modal popup, so the
// window's own shortcuts stay quiet while it is up.
Popup {
    id: root
    property var host   // Main's window
    readonly property var data_: Roon.yearOnRecord || ({})
    readonly property string status: data_.status || ""
    // Kept apart from the prop, which is sent whole whenever a button's state changes: the pages are built once.
    property var pages: []
    property int year: 0
    property int index: 0
    property bool forward: true
    readonly property bool ok: status === "ok" && pages.length > 0
    readonly property int count: pages.length + 1
    readonly property bool last: ok && index === count - 1
    readonly property var page: (ok && !last && pages[index]) || ({})
    readonly property var c: Y.scheme(ok && !last ? page.kind : "opening", Theme)
    readonly property bool motion: !Style.reduceMotion
    readonly property bool tall: width < 760 || width < height * 0.85

    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    dim: false
    focus: true
    closePolicy: Popup.CloseOnEscape
    background: Rectangle {
        color: root.c.bg
        Behavior on color { enabled: root.motion && root.opened; ColorAnimation { duration: Style.expressiveDurations.expressiveSlowEffects } }
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: ev => ev.accepted = true }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: root.motion ? Style.expressiveDurations.expressiveSlowEffects : 0 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: root.motion ? Style.expressiveDurations.expressiveEffects : 0 } }

    function begin() { index = 0; pages = []; Roon.muse("yearOnRecordOpen"); open(); }
    function step(by) {
        const to = Math.max(0, Math.min(count - 1, index + by));
        if (!ok || to === index) return;
        forward = to > index;
        index = to;
        flick.contentY = 0;
        content.forceActiveFocus();
        if (motion) turn.restart();
    }
    function take() {
        if (data_.status !== "ok") return;
        const next = JSON.stringify(Array.from(data_.pages || []).filter(p => !!Y.schemes[p.kind]));
        if (next !== JSON.stringify(pages)) { pages = JSON.parse(next); index = Math.min(index, pages.length); }
        year = data_.year || 0;
    }
    onData_Changed: {
        take();
        if (visible && !data_.status) Roon.muse("yearOnRecordOpen");   // loomd restarted under the open story
    }
    // The music starts once, with the story on the screen, and rests on the last page. Never in a screenshot run.
    property bool started: false
    readonly property bool silentRun: Qt.application.arguments.some(a => String(a).startsWith("--screenshot"))
    function startMusic() {
        if (started || !visible || !ok) return;
        started = true;
        music.tell({ action: "start" });
        if (last) music.tell({ sharing: true });
    }
    onOkChanged: { if (!ok) started = false; else if (!silentRun) startMusic(); }
    onVisibleChanged: if (!silentRun) startMusic()
    onLastChanged: if (started && ok) music.tell({ sharing: last })

    onAboutToShow: { if (host) host.popupOpened(root); take(); content.forceActiveFocus(); }
    onClosed: { if (host) host.popupClosed(root); Roon.muse("yearOnRecordClose"); started = false; pages = []; index = 0; }

    contentItem: FocusScope {
        id: content
        focus: true
        // Arrows turn the pages; up, down and the page keys scroll one that is longer than the window.
        Keys.onPressed: ev => {
            const by = { [Qt.Key_Up]: -80, [Qt.Key_Down]: 80, [Qt.Key_PageUp]: -flick.height * 0.8, [Qt.Key_PageDown]: flick.height * 0.8 }[ev.key];
            if (ev.key === Qt.Key_Left) root.step(-1);
            else if (ev.key === Qt.Key_Right) root.step(1);
            else if (ev.key === Qt.Key_Space && music.there && content.Window.activeFocusItem === content) music.toggle();
            else if (by) flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, flick.contentY + by));
            else if ((ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) && content.Window.activeFocusItem === content) root.step(1);
            else return;
            ev.accepted = true;
        }
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); }
        // A sideways swipe on a touch screen.
        DragHandler {
            id: swipe
            target: null
            acceptedDevices: Ui.touchHook ? PointerDevice.TouchScreen | PointerDevice.Mouse : PointerDevice.TouchScreen
            yAxis.enabled: false
            property real dx: 0
            onActiveTranslationChanged: if (active) dx = activeTranslation.x
            onActiveChanged: {
                if (active) dx = 0;
                else if (Math.abs(dx) > 56) root.step(dx < 0 ? 1 : -1);
            }
        }

        // Two big quiet shapes behind the page, turned a little further on every page.
        Item {
            anchors.fill: parent
            clip: true
            readonly property real d: Math.max(width, height) * 0.62
            YorShape { width: parent.d; height: width; x: parent.width - width * 0.62; y: -height * 0.42; lobes: 12; depth: 0.028; turn: root.index * 0.2; color: root.c.deco }
            YorShape { width: parent.d * 0.8; height: width; x: -width * 0.45; y: parent.height - height * 0.5; lobes: 8; depth: 0.045; turn: root.index * 0.2; color: root.c.deco }
        }

        // --- the top line: where we are, and the way out ---
        Item {
            id: head
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.tall ? Style.spacingL : (Style.spacingXL + Style.spacingS)
            anchors.rightMargin: root.tall ? Style.spacingS : Style.spacingXL
            height: 64
            Accessible.role: Accessible.StaticText
            LineText { id: where; visible: root.ok; anchors.verticalCenter: parent.verticalCenter; text: (root.index + 1) + " / " + root.count; font.weight: Style.fontWeightMedium; color: root.c.fg }
            Row {
                id: bits
                visible: root.ok
                anchors.left: where.right
                anchors.leftMargin: Style.spacingL
                anchors.right: music.there ? music.left : exit_.left
                anchors.rightMargin: Style.spacingL
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                Repeater {
                    model: root.count
                    delegate: Rectangle { required property int index; width: (bits.width - bits.spacing * (root.count - 1)) / root.count; height: 4; radius: 2; color: index <= root.index ? root.c.accent : Style.withAlpha(root.c.accent, 0.25) }
                }
            }
            YorMusic { id: music; c: root.c; narrow: root.tall; anchors.right: exit_.left; anchors.rightMargin: Style.spacingXS; anchors.verticalCenter: parent.verticalCenter }
            LoomIconButton { id: exit_; focusRingColor: root.c.accent; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "close"; iconColor: root.c.fg; tooltipText: "Close\tEsc"; onClicked: root.close() }
        }

        // --- the page ---
        DFlickable {
            id: flick
            visible: root.ok
            anchors.top: head.bottom
            anchors.bottom: foot.top
            anchors.left: parent.left
            anchors.right: parent.right
            contentHeight: Math.max(height, (root.last ? cards.implicitHeight : pg.implicitHeight) + pad * 2)
            readonly property real pad: root.tall ? Style.spacingS : Style.spacingL
            clip: true
            interactive: contentHeight > height
            Item {
                id: sheet
                width: flick.width
                height: flick.contentHeight
                YorPage {
                    id: pg
                    visible: !root.last
                    page: root.page
                    state3: root.data_
                    tall: root.tall
                    u: root.tall ? Math.max(0.85, Math.min(1.7, root.width / 412)) : Math.max(0.72, Math.min(1.6, Math.min(root.width / 1440, root.height / 900)))
                    roomW: Math.min(root.width - (root.tall ? 20 : 72) * u * 2, 1320 * u)
                    roomH: flick.height - flick.pad * 2
                    width: roomW
                    height: implicitHeight
                    x: (sheet.width - width) / 2
                    y: Math.max(flick.pad, (sheet.height - height) / 2)
                    onSavePlaylist: Roon.muse("yearOnRecordSavePlaylist")
                    onPlay: Roon.muse("yearOnRecordPlay")
                    onListenLater: Roon.muse("yearOnRecordListenLater")
                }
                YorShareList {
                    id: cards
                    k: pg
                    visible: root.last
                    pages: root.pages
                    x: pg.x
                    y: Math.max(flick.pad, (sheet.height - height) / 2)
                    onShare: i => shareDlg.get().begin(root.pages[i], root.year)
                }
                transform: Translate { id: slide }
            }
        }
        // One turn of the page: it slides in from the side it comes from, once.
        ParallelAnimation {
            id: turn
            NumberAnimation { target: slide; property: "x"; from: root.forward ? 72 : -72; to: 0; duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial }
            NumberAnimation { target: sheet; property: "opacity"; from: 0; to: 1; duration: Style.expressiveDurations.expressiveSlowEffects }
        }

        // --- loading, not yet, nothing to show, failed ---
        Column {
            visible: !root.ok
            anchors.centerIn: parent
            width: Math.min(parent.width - Style.spacingXL * 2, 620)
            spacing: Style.spacingL
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 160; height: 160
                YorShape { anchors.fill: parent; lobes: 10; depth: 0.035; color: root.c.accent }
                DLoadingIndicator { anchors.centerIn: parent; size: 64; visible: root.status === "loading"; running: visible && root.visible; color: root.c.onAccent }
                DIcon { anchors.centerIn: parent; visible: root.status !== "loading"; size: 72; color: root.c.onAccent; name: root.status === "pending" ? "hourglass_top" : root.status === "none" ? "music_off" : "sentiment_dissatisfied" }
            }
            YorText { k: pg; width: parent.width; horizontalAlignment: Text.AlignHCenter; px: root.tall ? 34 : 48; display: true; tint: root.c.fg; value: root.status === "loading" || root.status === "" ? "Getting your Year On Record…" : root.data_.title || "" }
            YorText { k: pg; width: parent.width; horizontalAlignment: Text.AlignHCenter; px: root.tall ? 16 : 20; tint: root.c.soft; value: root.data_.text || "" }
            LoomButton { anchors.horizontalCenter: parent.horizontalCenter; visible: !!root.data_.canRetry; variant: "filled"; buttonHeight: Style.buttonHeightM; iconName: "refresh"; text: "Try again"; onClicked: Roon.muse("yearOnRecordOpen") }
        }

        // --- the way on ---
        Item {
            id: foot
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.tall ? Style.spacingL : (Style.spacingXL + Style.spacingS)
            anchors.rightMargin: anchors.leftMargin
            height: root.ok ? 88 : 0
            visible: root.ok
            LoomButton { anchors.verticalCenter: parent.verticalCenter; visible: root.index > 0; variant: "text"; buttonHeight: Style.buttonHeightM; iconName: "arrow_back"; text: "Back"; textColor: root.c.fg; onClicked: root.step(-1) }
            LoomButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                buttonHeight: Style.buttonHeightM
                iconName: root.last ? "check" : "arrow_forward"
                iconTrailing: !root.last
                backgroundColor: root.c.accent
                textColor: root.c.onAccent
                text: root.last ? "Done" : root.index === 0 ? "See your year" : "Continue"
                onClicked: root.last ? root.close() : root.step(1)
            }
        }
    }
    Lazy { id: shareDlg; YorShareDialog {} }

    // Screenshot hooks, --screenshot yor-<what>: a page's number or kind, "last", "last-all", "state" (whatever the daemon
    // answers), "gift" (the button alone); "+story" / "+feed" then opens that page's card.
    // "+music", "+volume" and "+muted" (only with --socket, a mock) start the music and show its control closed, open and muted.
    property string _hook
    function hook(what) {
        if (what === "gift") return;
        _hook = what;
        host.hookPending = true;
        begin();
        shot.start();
    }
    Timer {
        id: shot
        interval: 500
        repeat: true
        property int calm: 0
        onTriggered: {
            if (root._hook !== "" && (root.ok || root._hook === "state")) {
                const w = root._hook.split("+"), n = parseInt(w[0]);
                root._hook = "";
                if (w[0].startsWith("last")) { root.index = root.count - 1; cards.all = w[0] === "last-all"; }
                else if (w[0] !== "state") root.index = n > 0 ? Math.min(n, root.count) - 1 : Math.max(0, root.pages.findIndex(p => p.kind === w[0]));
                if (["music", "volume", "muted"].indexOf(w[1]) >= 0) {
                    if (Qt.application.arguments.indexOf("--socket") < 0) return;
                    root.startMusic();
                    if (w[1] === "muted") music.tell({ muted: true });
                    music.held = w[1] !== "music";
                } else if (w[1]) { shareDlg.get().feed = w[1] === "feed"; shareDlg.get().begin(root.page, root.year); }
                return;
            }
            calm = root._hook === "" && pg.pending === 0 && (!shareDlg.shown || shareDlg.get().ready) ? calm + 1 : 0;
            if (calm >= 2) { stop(); root.host.hookPending = false; }
        }
    }
}
