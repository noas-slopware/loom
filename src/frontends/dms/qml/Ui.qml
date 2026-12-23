pragma Singleton
import QtQuick
import QtCore

// Design tokens, copied from Dux Modular Shell's DCommon/Common/Style.qml (MIT).
// Colours, fonts and shape come from the live Theme singleton.
QtObject {
    // A row or cell asks for its ⋯ menu at the pointer (right-click, touch long-press):
    // Main.qml opens it (the item's own ⋯ button asks the same way).
    signal contextMenu(string kind, string oid, var item, real x, real y, var hint)
    // A ⋯ button asks for its row's item menu (anchored under the button) without the page having to pass it up.
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    // How many selection bars are up right now (widgets/SelectionBar.qml); the shell's Back to top button waits while one is.
    property int selectionBars: 0
    // The selection bar's ⋯ asks for the item menu of the selection (widgets/SelectionBar.qml): `selection` is {oids} or
    // {page, all, except}; Main opens it under the button.
    signal selectionMenu(string kind, var selection, var anchorItem, var hint)
    // The bar's Merge asks for Roon's merge dialog; Main says how it ended.
    signal mergeRequested(string kind, var selection)
    signal mergeFinished(bool ok)
    // Roon's busy window (win_spinner): a call that waits for the Core's answer asks for it with one of
    // the label__spinner_* texts, the shell (ShellA) shows it until busyDone (widgets/CallResultWatcher).
    // An editor's artwork preview asks for Roon's bigger_image_dialog (shell/BigImageDialog, hosted by ShellA).
    signal bigImage(string key)
    signal busy(string text)
    signal busyDone
    // An item menu's "Edit..." (Roon: the track and album editors).
    signal editRequested(string kind, string oid)
    // Client prefs (Settings > Appearance): hover tooltips. Stored with the other client settings.
    readonly property bool tooltips: clientStore.tooltips
    function setTooltips(on) { clientStore.tooltips = on; }
    property var _clientStore: Settings { id: clientStore; category: "client"; property bool tooltips: true; property string textSize: "default" }
    // Roon's "Text size" (Settings > General): "Default", "Large", "Very Large".
    readonly property string textSize: clientStore.textSize
    function setTextSize(v) { clientStore.textSize = v; }
    readonly property real textScale: textSize === "verylarge" ? 1.3 : textSize === "large" ? 1.15 : 1.0
    // Created early so "Hide mouse pointer" applies from the start.
    readonly property bool pointerHidden: Tools.pointerHidden
    // Roon's web links (Learn more, store pages, help). Test runs (--screenshot, --mock, a mock socket) only log
    // them, so nothing leaves the sandbox.
    // Screenshot hook (qml/ShotsC.qml): what an opened dialog should do next (a menu, a sub-dialog).
    property string cHook: ""
    function openWebLink(url) { openExternal(url); }   // one sandbox check: openExternal
    // Screenshot hook (--touch-hook): a held mouse press counts as a touch long-press.
    readonly property bool touchHook: Qt.application.arguments.indexOf("--touch-hook") >= 0
    function openWeb(url) { openExternal(url); }   // one sandbox check: openExternal
    // Window size class (M3): compact is under 600 dp wide. The shell drops the permanent rail for a drawer,
    // stacks the player bar and shows the queue as a full-width sheet; pages read this to reflow.
    property bool compact: false
    readonly property real spacingXXS: 2
    readonly property real spacingXS: 4
    readonly property real spacingS: 8
    readonly property real spacingM: 12
    readonly property real spacingL: 16
    readonly property real spacingXL: 24
    readonly property real spacingXXL: 32

    readonly property real fontSizeSmall: 12 * Theme.fontScale * textScale
    readonly property real fontSizeMedium: 14 * Theme.fontScale * textScale
    readonly property real fontSizeLarge: 16 * Theme.fontScale * textScale
    readonly property real fontSizeXLarge: 20 * Theme.fontScale * textScale
    readonly property real fontSizeXXLarge: 28 * Theme.fontScale * textScale
    readonly property real fontSizeDisplay: 36 * Theme.fontScale * textScale
    readonly property real fontSizeDisplayMedium: 45 * Theme.fontScale * textScale   // M3 display-medium
    readonly property real fontSizeDisplayLarge: 57 * Theme.fontScale * textScale
    readonly property int fontWeightMedium: Math.min(1000, Theme.fontWeight + 100)
    readonly property int fontWeightBold: Math.min(1000, Theme.fontWeight + 300)

    readonly property real iconSizeSmall: 16
    readonly property real iconSizeMedium: 20
    readonly property real iconSize: 24
    readonly property real iconSizeLarge: 32
    readonly property real buttonHeightXS: 32
    readonly property real buttonHeightS: 40
    readonly property real buttonHeightM: 56

    // Legacy durations (DMS Style.qml), for plain fades.
    readonly property int shortDuration: 75
    readonly property int mediumDuration: 150
    readonly property int longDuration: 250
    readonly property int extraLongDuration: 500
    readonly property var curveStandard: [0.2, 0, 0, 1, 1, 1]
    readonly property var curveEmphasizedDecel: [0.05, 0.7, 0.1, 1, 1, 1]

    // M3 Expressive motion: the spring tokens as curves + durations
    // (m3.material.io/styles/motion/overview/specs, "Web: Convert springs to curves";
    // DMS uses the same values). Spatial = position/size/shape, effects = colour/opacity.
    readonly property var curveFastSpatial: [0.42, 1.67, 0.21, 0.90, 1, 1]
    readonly property int fastSpatial: 350
    readonly property var curveDefaultSpatial: [0.38, 1.21, 0.22, 1.00, 1, 1]
    readonly property int defaultSpatial: 500
    readonly property var curveSlowSpatial: [0.39, 1.29, 0.35, 0.98, 1, 1]
    readonly property int slowSpatial: 650
    readonly property var curveFastEffects: [0.31, 0.94, 0.34, 1.00, 1, 1]
    readonly property int fastEffects: 150
    readonly property var curveDefaultEffects: [0.34, 0.80, 0.34, 1.00, 1, 1]
    readonly property int defaultEffects: 200
    readonly property var curveSlowEffects: [0.34, 0.88, 0.34, 1.00, 1, 1]
    readonly property int slowEffects: 300
    // Older names still used by a few widgets.
    readonly property var curveExpressiveFastSpatial: curveFastSpatial
    readonly property var curveExpressiveEffects: curveDefaultEffects

    // State layers: DMS's values (Style.qml stateLayer*), which differ from M3's 0.10 press/focus.
    readonly property real hoverOpacity: 0.08
    readonly property real focusOpacity: 0.12
    readonly property real pressOpacity: 0.12
    readonly property real selectedOpacity: 0.12

    // Layout.
    readonly property real sidebarWidth: 248
    readonly property real footerHeight: 88
    readonly property real coverCell: Roon.prefs.allowMoreCovers ? 140 : 184

    // Any CJK in a string (kana, kanji, hangul, CJK punctuation, fullwidth forms,
    // supplementary-plane ideographs) means the whole string gets the sans font,
    // like Roon does: the serif display face has no CJK and mixed fallbacks look wrong.
    readonly property var cjkPattern: /[\u1100-\u11FF\u2E80-\u2FDF\u3000-\u303F\u3040-\u30FF\u3100-\u312F\u3130-\u318F\u3190-\u31FF\u3200-\u32FF\u3300-\u33FF\u3400-\u4DBF\u4E00-\u9FFF\uA960-\uA97F\uAC00-\uD7FF\uF900-\uFAFF\uFE30-\uFE4F\uFF00-\uFFEF]|[\uD840-\uD87F][\uDC00-\uDFFF]/
    function hasCjk(text) {
        return !!text && cjkPattern.test(text);
    }
    function displayFamily(text) {
        return hasCjk(text) ? Theme.fontFamily : Theme.displayFontFamily;
    }
    // The serif face is regular; sans at display sizes needs more weight to hold up.
    function displayWeight(text) {
        return hasCjk(text) ? fontWeightBold : Font.Normal;
    }

    // Roon's artist placeholder, ported from the client (brooexposure_BROKERPerformerLite.initials and its
    // Preprocess): drop apostrophes, punctuation -> space (.NET char.IsPunctuation = Unicode P*), runs of
    // white space -> one space, char.ToUpperInvariant per UTF-16 unit (1:1, so ß stays ß), trim; only an
    // empty result retries with punctuation kept ("!!!" stays empty: no initials). Then OF/THE/TO/FROM/A
    // are dropped (unless that leaves one of two words), one word gives first + last char
    // ("C.H.I.N.O." -> CO, シャロ -> シロ, PAGE -> PE; a leading digit gives the first two), more words the
    // first chars of the first and last word. Character classes: Unicode 16 BMP tables (.NET works per char).
    readonly property var _netPunct: /[\u0021-\u0023\u0025-\u002A\u002C-\u002F\u003A\u003B\u003F\u0040\u005B-\u005D\u005F\u007B\u007D\u00A1\u00A7\u00AB\u00B6\u00B7\u00BB\u00BF\u037E\u0387\u055A-\u055F\u0589\u058A\u05BE\u05C0\u05C3\u05C6\u05F3\u05F4\u0609\u060A\u060C\u060D\u061B\u061D-\u061F\u066A-\u066D\u06D4\u0700-\u070D\u07F7-\u07F9\u0830-\u083E\u085E\u0964\u0965\u0970\u09FD\u0A76\u0AF0\u0C77\u0C84\u0DF4\u0E4F\u0E5A\u0E5B\u0F04-\u0F12\u0F14\u0F3A-\u0F3D\u0F85\u0FD0-\u0FD4\u0FD9\u0FDA\u104A-\u104F\u10FB\u1360-\u1368\u1400\u166E\u169B\u169C\u16EB-\u16ED\u1735\u1736\u17D4-\u17D6\u17D8-\u17DA\u1800-\u180A\u1944\u1945\u1A1E\u1A1F\u1AA0-\u1AA6\u1AA8-\u1AAD\u1B4E\u1B4F\u1B5A-\u1B60\u1B7D-\u1B7F\u1BFC-\u1BFF\u1C3B-\u1C3F\u1C7E\u1C7F\u1CC0-\u1CC7\u1CD3\u2010-\u2027\u2030-\u2043\u2045-\u2051\u2053-\u205E\u207D\u207E\u208D\u208E\u2308-\u230B\u2329\u232A\u2768-\u2775\u27C5\u27C6\u27E6-\u27EF\u2983-\u2998\u29D8-\u29DB\u29FC\u29FD\u2CF9-\u2CFC\u2CFE\u2CFF\u2D70\u2E00-\u2E2E\u2E30-\u2E4F\u2E52-\u2E5D\u3001-\u3003\u3008-\u3011\u3014-\u301F\u3030\u303D\u30A0\u30FB\uA4FE\uA4FF\uA60D-\uA60F\uA673\uA67E\uA6F2-\uA6F7\uA874-\uA877\uA8CE\uA8CF\uA8F8-\uA8FA\uA8FC\uA92E\uA92F\uA95F\uA9C1-\uA9CD\uA9DE\uA9DF\uAA5C-\uAA5F\uAADE\uAADF\uAAF0\uAAF1\uABEB\uFD3E\uFD3F\uFE10-\uFE19\uFE30-\uFE52\uFE54-\uFE61\uFE63\uFE68\uFE6A\uFE6B\uFF01-\uFF03\uFF05-\uFF0A\uFF0C-\uFF0F\uFF1A\uFF1B\uFF1F\uFF20\uFF3B-\uFF3D\uFF3F\uFF5B\uFF5D\uFF5F-\uFF65]/
    readonly property var _netDigit: /[\u0030-\u0039\u0660-\u0669\u06F0-\u06F9\u07C0-\u07C9\u0966-\u096F\u09E6-\u09EF\u0A66-\u0A6F\u0AE6-\u0AEF\u0B66-\u0B6F\u0BE6-\u0BEF\u0C66-\u0C6F\u0CE6-\u0CEF\u0D66-\u0D6F\u0DE6-\u0DEF\u0E50-\u0E59\u0ED0-\u0ED9\u0F20-\u0F29\u1040-\u1049\u1090-\u1099\u17E0-\u17E9\u1810-\u1819\u1946-\u194F\u19D0-\u19D9\u1A80-\u1A89\u1A90-\u1A99\u1B50-\u1B59\u1BB0-\u1BB9\u1C40-\u1C49\u1C50-\u1C59\uA620-\uA629\uA8D0-\uA8D9\uA900-\uA909\uA9D0-\uA9D9\uA9F0-\uA9F9\uAA50-\uAA59\uABF0-\uABF9\uFF10-\uFF19]/
    readonly property var _netSpace: /[\u0009-\u000D\u0020\u0085\u00A0\u1680\u2000-\u200A\u2028\u2029\u202F\u205F\u3000]/
    function _netTrim(s) {
        let a = 0, b = s.length;
        while (a < b && _netSpace.test(s[a])) ++a;
        while (b > a && _netSpace.test(s[b - 1])) --b;
        return s.substring(a, b);
    }
    function initials(name) {
        const src = _netTrim(name || "");
        const prep = puncOk => {
            let out = "";
            let space = false;
            for (let i = 0; i < src.length; ++i) {
                let c = src[i];
                if (c === "'")
                    continue;
                if (!puncOk && _netPunct.test(c))
                    c = " ";
                if (_netSpace.test(c)) {
                    if (!space)
                        out += " ";
                    space = true;
                } else {
                    const u = c.toUpperCase();
                    out += u.length === 1 ? u : c;
                    space = false;
                }
            }
            if (out.length > 0)
                return _netTrim(out);
            return puncOk ? "" : prep(true);
        };
        const s = prep(false);
        if (s === "")
            return "";
        const all = s.split(" ").filter(w => w.length > 0);
        const kept = all.filter(w => !["OF", "THE", "TO", "FROM", "A"].includes(w));
        const words = kept.length === 1 && all.length === 2 ? all : kept;
        if (words.length === 0)
            return "";
        if (words.length === 1) {
            const w = words[0];
            if (w.length === 1)
                return w;
            return _netDigit.test(w[0]) ? w.substring(0, 2) : w[0] + w[w.length - 1];
        }
        return words[0][0] + words[words.length - 1][0];
    }

    // A zone output's volume as Roon writes it: "Fixed" without volume control, "-20 dB"
    // for dB outputs, plain numbers otherwise.
    function volumeText(output) {
        if (!output)
            return "";
        if (!output.hasVolume)
            return "Fixed";
        const v = Math.round(output.volume * 10) / 10;
        return output.volumeType === "db" ? v + " dB" : String(Math.round(output.volume));
    }

    // A page's split Play button as Roon's play_button_logic builds it from Settings > Play actions (prop playActions):
    // the category's first item is the one-click action, the rest the menu. `skip` names actions the page draws as its own
    // button (Start radio). The Queue entry carries the queue's remaining time, "Queue (12:34)". `items` empty = no button.
    readonly property var playIcons: ({ now: "play_arrow", next: "playlist_play", queue: "queue_music", shuffle: "shuffle", radio: "radio",
                                        nowFromHere: "play_arrow", nextFromHere: "playlist_play", queueFromHere: "queue_music" })
    function playButton(category, skip) {
        const pa = Roon.playActions;
        const cats = pa && pa.categories ? pa.categories : [];
        const labels = pa && pa.labels ? pa.labels : ({});
        let c = null;
        for (let i = 0; i < cats.length; ++i)
            if (cats[i].id === category) c = cats[i];
        if (!c)
            return { found: false, first: "now", text: "Play now", icon: "play_arrow", menu: [], hasMenu: false, empty: false };
        const items = (c.items || []).filter(h => !skip || skip.indexOf(h) < 0);
        const secs = Roon.queueInfo.lengthSecondsRemaining;
        const label = h => (labels[h] || h) + (h === "queue" && secs > 0 ? " (" + formatTime(secs) + ")" : "");
        return { found: true, first: items.length ? items[0] : "now", text: items.length ? label(items[0]) : "", icon: items.length ? (playIcons[items[0]] || "play_arrow") : "play_arrow",
                 menu: items.slice(1).map(h => ({ text: label(h), icon: playIcons[h] || "play_arrow", action: h })), hasMenu: items.length > 1, empty: items.length === 0 };
    }
    function formatTime(seconds) {
        if (seconds === undefined || seconds < 0 || isNaN(seconds))
            return "";
        const s = Math.floor(seconds % 60);
        const m = Math.floor(seconds / 60) % 60;
        const h = Math.floor(seconds / 3600);
        const ss = s < 10 ? "0" + s : "" + s;
        if (h > 0)
            return h + ":" + (m < 10 ? "0" + m : m) + ":" + ss;
        return m + ":" + ss;
    }

    // Editorial markdown (Wikipedia / TiVo) -> styled RichText HTML. Avoids Qt's GFM
    // MarkdownText turning CJK ~...~ tildes (e.g. "~연애 시리즈~") into strikethrough,
    // and gives headings and paragraphs clean vertical spacing.
    function formatEditorialHtml(md, linkColor) {
        if (!md)
            return "";
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
        const inlineFmt = raw => {
            const cleaned = raw.replace(/!\[[^\]]*\]\([^)]*\)/g, "");
            const tokens = [];
            let s = cleaned.replace(/\[([^\]]+)\]\(([^()\s]*(?:\([^()\s]*\)[^()\s]*)*)\)/g, (m, label, href) => {
                const idx = tokens.length;
                tokens.push('<a href="' + esc(href) + '" style="color:' + linkColor + '; text-decoration:none;">' + esc(label) + '</a>');
                return "\uE000" + idx + "\uE001";
            });
            s = esc(s);
            s = s.replace(/\*\*([^*]+)\*\*/g, "<b>$1</b>");
            s = s.replace(/__([^_]+)__/g, "<b>$1</b>");
            s = s.replace(/(^|[^\w*])\*([^*\n]+)\*(?!\*)/g, "$1<i>$2</i>");
            s = s.replace(/`([^`]+)`/g, "<code>$1</code>");
            s = s.replace(/\uE000(\d+)\uE001/g, (m, i) => tokens[Number(i)]);
            return s;
        };

        const lines = String(md).replace(/\r\n?/g, "\n").split("\n");
        const blocks = [];
        let buf = [];
        const flush = () => {
            if (buf.length > 0) {
                blocks.push(buf);
                buf = [];
            }
        };
        for (let i = 0; i < lines.length; ++i) {
            const line = lines[i];
            if (/^\s*$/.test(line)) {
                flush();
            } else if (/^\s{0,3}#{1,6}\s+/.test(line)) {
                flush();
                blocks.push([line]);
            } else {
                buf.push(line);
            }
        }
        flush();

        const html = [];
        for (let i = 0; i < blocks.length; ++i) {
            const b = blocks[i];
            const first = b[0].trim();
            const hm = b.length === 1 ? first.match(/^(#{1,6})\s+(.+?)\s*#*$/) : null;
            if (hm) {
                const level = hm[1].length;
                const sz = level <= 2 ? "1.14em" : "1.05em";
                const mt = i === 0 ? "0" : "14px";
                html.push('<p style="margin-top:' + mt + '; margin-bottom:4px; font-weight:700; font-size:' + sz + ';">' + inlineFmt(hm[2]) + '</p>');
                continue;
            }
            if (b.every(l => /^\s*[-*+]\s+/.test(l))) {
                const items = b.map(l => '<li>' + inlineFmt(l.replace(/^\s*[-*+]\s+/, "")) + '</li>').join("");
                html.push('<ul style="margin-top:4px; margin-bottom:10px;">' + items + '</ul>');
                continue;
            }
            const mb = i === blocks.length - 1 ? "0" : "10px";
            const joined = b.map(l => inlineFmt(l.trim())).filter(l => l !== "").join("<br/>");
            if (joined !== "")
                html.push('<p style="margin-top:0; margin-bottom:' + mb + ';">' + joined + '</p>');
        }
        return html.join("");
    }
    // Counts with grouped thousands and the singular for one: "6,754 tracks", "1 track".
    function countOf(n, noun) {
        const c = Math.round(Number(n) || 0);
        return c.toLocaleString(Qt.locale(), "f", 0) + " " + (c === 1 ? String(noun).replace(/s$/, "") : noun);
    }
    // Test runs (--screenshot, --mock, --dry-run or a mock loomd socket) never leave the sandbox: links and
    // files are only logged, never handed to a browser or another app.
    readonly property bool sandboxed: {
        const a = Qt.application.arguments;
        return a.indexOf("--screenshot") >= 0 || a.indexOf("--mock") >= 0 || a.indexOf("--dry-run") >= 0 || a.some(x => String(x).indexOf("loomd-mock") >= 0);
    }
    // An image address that may be fetched: a run against a mock (--mock or a loomd-mock socket) never loads a
    // remote image, since the mock's data names the images of a real Core.
    readonly property bool mockRun: Qt.application.arguments.indexOf("--mock") >= 0 || Qt.application.arguments.some(x => String(x).indexOf("loomd-mock") >= 0)
    function imageSource(url) {
        const u = String(url || "");
        return mockRun && /^https?:/i.test(u) && !/^https?:\/\/(127\.0\.0\.1|localhost)[:\/]/i.test(u) ? "" : u;
    }
    // Mastodon and Bluesky, on every share surface in this order. Their compose page opens with the text filled in
    // (base/ShareTargets.h); neither takes a picture by link, so a card goes to the clipboard first: `copy` is a function that
    // copies it and calls back with whether that worked. shared() runs once the page is open.
    readonly property var shareSites: [{ id: "mastodon", name: "Mastodon" }, { id: "bluesky", name: "Bluesky" }]
    function shareText(site, text) { openExternal(Roon.shareComposeUrl(site, text)); }
    function shareCard(site, text, copy, shared) {
        copy(ok => {
            if (!ok) { Roon.message("Couldn’t copy the card, so nothing was opened."); return; }
            shareText(site, text);
            Roon.message("Card copied. Paste it into your post.");
            if (shared) shared();
        });
    }
    // "<title> by <artist>", or the title alone when nobody is named.
    function titleBy(title, artist) { return title && artist ? title + " by " + artist : title || artist || ""; }
    function openExternal(url) {
        if (!url)
            return;
        if (sandboxed) {
            console.log("loom: open (sandboxed) " + url);
            return;
        }
        Qt.openUrlExternally(url);
    }
}
