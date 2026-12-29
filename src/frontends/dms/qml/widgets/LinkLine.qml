import QtQuick
import Loom
import qs.DCommon.Common

// "On <album>", "Composed by A, B": a label and links in ONE text layout, so CJK and Latin
// runs share a baseline (a label Text next to a link Text sat at different heights once the
// CJK fallback gave its line a taller box). links: [{ key, name }]; a click emits
// activated(key). Links are plain text until hovered (Roon's credits).
// Qt does not elide rich text (elide and maximumLineCount are ignored and the text runs past its
// width), so with elide set the line keeps as many whole links as fit in maximumLineCount lines
// (one line when it doesn't wrap) and ends in "…"; a first link too long on its own is cut.
LineText {
    id: root
    property string label
    property var links: []
    property string separator: ", "
    property real fontSize: Style.fontSizeSmall
    property color nameColor: Style.onSurface
    property color labelColor: Style.onSurfaceVariant
    signal activated(string key)
    // "artist" (or another menu kind): right-click / long-press on a link whose part has an `oid` opens that item's menu.
    property string menuKind: ""

    // How many links are shown (all unless eliding cut some).
    property int fitted: links.length
    property int fittedChars: -1   // >= 0: the last shown link keeps only this many characters
    readonly property bool eliding: elide !== Text.ElideNone

    function esc(t) { return String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;"); }
    function compose(count, hot, chars) {
        // A local copy: the text binding re-runs compose while the item is being torn down, when root's functions are
        // already gone ("root.esc is not a function").
        const esc = t => String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        const cut = chars !== undefined && chars >= 0;
        // Parts without a key or oid that aren't nameOnly people (e.g. "&", ", ", " feat. " from Roon's LocalizedPerformedBy) are
        // verbatim joiners between links and are kept as is without inserting root.separator.
        const verbatim = root.links.some(p => !p.key && !p.oid && !p.nameOnly);
        const names = root.links.slice(0, count).map((p, i) => {
            const lit = hot !== "" && hot === String(p.key);
            const c = lit ? Style.primary : root.nameColor;
            const shown = cut && i === count - 1 ? Array.from(String(p.name)).slice(0, chars).join("") : p.name;
            const name = (lit ? "<u>" : "") + esc(shown) + (lit ? "</u>" : "");
            return p.key !== undefined && p.key !== "" ? "<a href=\"" + esc(p.key) + "\"><font color=\"" + c + "\">" + name + "</font></a>"
                                                       : "<font color=\"" + root.nameColor + "\">" + name + "</font>";
        }).join(verbatim ? "" : esc(root.separator));
        return "<style>a { text-decoration: none; }</style>" + (root.label ? esc(root.label) + " " : "") + names
                + (cut || count < root.links.length ? "<font color=\"" + root.nameColor + "\">…</font>" : "");
    }
    // lineCount stays 1 for rich text, so lines are counted by height against one line of it.
    property real lineH: 0
    function fits(count, chars) {
        measure.text = compose(count, "", chars);
        measure.forceLayout();
        return root.wrapMode === Text.NoWrap ? measure.implicitWidth <= root.width + 0.5
                                             : measure.implicitHeight <= root.lineH * (Math.max(1, root.maximumLineCount) + 0.5);
    }
    // Largest count that fits (whole links only; the first one always shows, clipped if need be).
    function refit() {
        const n = root.links.length;
        root.fittedChars = -1;
        if (!root.eliding || n === 0 || root.width <= 0) {
            root.fitted = n;
            return;
        }
        if (root.wrapMode !== Text.NoWrap) {
            // One line: the label and the first character of the first link (its script's line box).
            const esc = t => String(t).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");   // see compose()
            measure.text = "<style>a { text-decoration: none; }</style>" + (root.label ? esc(root.label) + " " : "")
                    + esc(Array.from(String(root.links[0].name)).slice(0, 1).join(""));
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
            // Even the first link alone is too long: keep as many of its characters as fit.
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
    // One refit per event-loop turn, however many of these change together. The timer is the item's own child, so a
    // pending refit dies with the item: Qt.callLater(refit) kept it queued past a dropped page's context and ran it on a
    // cleared context at teardown ("QQmlVMEMetaObject: ... evaluate a function in an invalid context", once per row).
    Timer { id: refitSoon; interval: 0; onTriggered: root.refit() }
    onLinksChanged: refitSoon.restart()
    onLabelChanged: refitSoon.restart()
    onWidthChanged: refitSoon.restart()
    onFontChanged: refitSoon.restart()
    onWrapModeChanged: refitSoon.restart()
    onMaximumLineCountChanged: refitSoon.restart()
    onElideChanged: refitSoon.restart()
    Component.onCompleted: refit()

    visible: links.length > 0
    clip: eliding
    font.pixelSize: fontSize
    textFormat: Text.RichText
    wrapMode: Text.WordWrap
    elide: Text.ElideNone
    color: labelColor
    linkColor: nameColor
    text: compose(Math.min(fitted, links.length), hoveredLink, fittedChars)
    onLinkActivated: link => { if (!linkCtx.consumeClick()) root.activated(link); }
    HoverHandler { cursorShape: root.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
    ContextTap {
        id: linkCtx
        enabled: root.menuKind !== ""
        onRequested: (x, y) => {
            const k = root.linkAt(x, y);
            const part = k !== "" ? root.links.find(l => String(l.key) === k) : null;
            if (part && part.oid)
                Ui.contextMenu(root.menuKind, String(part.oid), root, x, y, { title: part.name || "", round: root.menuKind === "artist" });
        }
    }

    // Lays out candidate texts for refit(); never shown.
    Text {
        id: measure
        visible: false
        width: root.wrapMode === Text.NoWrap ? undefined : root.width
        font: root.font
        textFormat: Text.RichText
        wrapMode: root.wrapMode
        renderType: root.renderType
    }
}
