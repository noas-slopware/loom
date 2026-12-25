import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Performed by A, B", "On <album>", "Playlists: X": a label and links in ONE text layout (CJK
// and Latin runs share a baseline). links: [{ key, name, kind? }]; a part without a key or oid that
// isn't a nameOnly person is a verbatim joiner (Roon's "&", " feat. "), so then no separator is inserted.
// A click routes loom://<kind>/<key> through Router (unless routed is false) and emits activated.
// Rich text ignores elide: with elide set, the line keeps as many whole links as fit in
// maximumLineCount lines (one when it doesn't wrap) and ends in "…" (port of DMS LinkLine).
Controls.Label {
    id: root
    property string label
    property var links: []
    property string kind: "artist"         // default kind for links without their own
    property string separator: ", "
    property bool secondary: false         // names in the secondary text colour
    property bool routed: true
    signal activated(string kind, string key)

    property int fitted: links.length
    property int fittedChars: -1
    readonly property bool eliding: elide !== Text.ElideNone
    readonly property color nameColor: secondary ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor

    function esc(t) { return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;"); }
    function compose(count, hot, chars) {
        const cut = chars !== undefined && chars >= 0;
        const verbatim = root.links.some(p => !p.key && !p.oid && !p.nameOnly);
        const names = root.links.slice(0, count).map((p, i) => {
            const shown = cut && i === count - 1 ? Array.from(String(p.name)).slice(0, chars).join("") : p.name;
            if (p.key === undefined || p.key === "")
                return "<font color=\"" + root.nameColor + "\">" + root.esc(shown) + "</font>";
            const href = Router.href(p.kind || root.kind, p.key);
            const lit = hot !== "" && hot === href;
            const c = lit ? Kirigami.Theme.linkColor : root.nameColor;
            return "<a href=\"" + root.esc(href) + "\"><font color=\"" + c + "\">" + (lit ? "<u>" : "") + root.esc(shown) + (lit ? "</u>" : "") + "</font></a>";
        }).join(verbatim ? "" : root.esc(root.separator));
        return "<style>a { text-decoration: none; }</style>" + (root.label ? root.esc(root.label) + " " : "") + names
                + (cut || count < root.links.length ? "<font color=\"" + root.nameColor + "\">…</font>" : "");
    }
    property real lineH: 0
    function fits(count, chars) {
        measure.text = compose(count, "", chars);
        measure.forceLayout();
        return root.wrapMode === Text.NoWrap ? measure.implicitWidth <= root.width + 0.5
                                             : measure.implicitHeight <= root.lineH * (Math.max(1, root.maximumLineCount) + 0.5);
    }
    function refit() {
        const n = root.links.length;
        root.fittedChars = -1;
        if (!root.eliding || n === 0 || root.width <= 0) {
            root.fitted = n;
            return;
        }
        if (root.wrapMode !== Text.NoWrap) {
            measure.text = "<style>a { text-decoration: none; }</style>" + (root.label ? root.esc(root.label) + " " : "")
                    + root.esc(Array.from(String(root.links[0].name)).slice(0, 1).join(""));
            measure.forceLayout();
            root.lineH = measure.implicitHeight;
        }
        if (fits(n)) {
            root.fitted = n;
            return;
        }
        let lo = 1, hi = Math.max(1, n - 1);
        while (lo < hi) {
            const mid = Math.ceil((lo + hi) / 2);
            if (fits(mid))
                lo = mid;
            else
                hi = mid - 1;
        }
        root.fitted = lo;
        if (lo === 1 && !fits(1)) {
            let a = 0, b = Array.from(String(root.links[0].name)).length - 1;
            while (a < b) {
                const mid = Math.ceil((a + b) / 2);
                if (fits(1, mid))
                    a = mid;
                else
                    b = mid - 1;
            }
            root.fittedChars = a;
        }
    }
    onLinksChanged: refitTimer.restart()
    onLabelChanged: refitTimer.restart()
    onWidthChanged: refitTimer.restart()
    onFontChanged: refitTimer.restart()
    onWrapModeChanged: refitTimer.restart()
    onMaximumLineCountChanged: refitTimer.restart()
    onElideChanged: refitTimer.restart()
    // A Timer, not Qt.callLater: that one still runs after the line is destroyed (a rebuilt list) and throws.
    Timer {
        id: refitTimer
        interval: 0
        onTriggered: root.refit()
    }
    Component.onCompleted: refit()

    visible: links.length > 0
    clip: eliding
    textFormat: Text.RichText
    wrapMode: Text.WordWrap
    color: Kirigami.Theme.disabledTextColor
    text: compose(Math.min(fitted, links.length), hoveredLink, fittedChars)
    onLinkActivated: link => {
        const m = String(link).match(/^loom:\/\/([a-z]+)\/(.*)$/);
        if (m)
            root.activated(m[1], decodeURIComponent(m[2]));
        if (root.routed)
            Router.open(link);
    }
    HoverHandler { cursorShape: root.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
    // Right click / long press on a name: that item's menu, when the link carries its oid (credits, people).
    function menuAt(x, y) {
        const m = String(root.linkAt(x, y)).match(/^loom:\/\/([a-z]+)\/(.*)$/);
        if (!m || !Router.window)
            return;
        const key = decodeURIComponent(m[2]);
        const p = root.links.find(l => String(l.key) === key && (l.kind || root.kind) === m[1]);
        if (!p || !p.oid || m[1] !== "artist")
            return;
        if (Date.now() - Router.lastFire < 400)
            return;
        Router.lastFire = Date.now();
        Router.window.openContextMenuAt("artist", String(p.oid), { title: p.name || "" }, root, x, y);
    }
    TapHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedButtons: Qt.RightButton
        onTapped: (point, button) => root.menuAt(point.position.x, point.position.y)
    }
    TapHandler {
        acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
        longPressThreshold: 0.6
        onLongPressed: root.menuAt(point.position.x, point.position.y)
    }

    Text {
        id: measure
        visible: false
        width: root.wrapMode === Text.NoWrap ? undefined : root.width
        font: root.font
        textFormat: Text.RichText
        wrapMode: root.wrapMode
    }
}
