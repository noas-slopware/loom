pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// Shared formatting rules (ports of DMS Ui.qml and the credit-line logic of its AlbumPage /
// NowPlayingPage), so every page shows numbers, names and credits the way Roon does.
QtObject {
    id: ui

    // The one spacing scale (Kirigami.Units multiples). Pages use these names, never a bare number:
    //   gutter      the page edge, and the edge of every list, grid and shelf on it
    //   cardGap     between neighbouring cards, tiles and covers
    //   sectionGap  between two sections of a page (the visible gap, shelves are as tall as their cells)
    //   blockGap    between the blocks of a detail page (album, artist, work, genre, tag, search)
    //   toolbarGap  between controls in a toolbar or a button row
    //   textGap     between a cell's title, subtitle and meta lines
    readonly property real gutter: Kirigami.Units.largeSpacing
    readonly property real cardGap: Kirigami.Units.largeSpacing
    readonly property real sectionGap: Kirigami.Units.gridUnit * 1.5
    readonly property real blockGap: Kirigami.Units.largeSpacing * 1.5   // between the blocks of a detail page (header, review, tracks)
    readonly property real toolbarGap: Kirigami.Units.smallSpacing
    readonly property real textGap: Kirigami.Units.smallSpacing / 2
    // An ItemDelegate row outside a ListView (a Repeater, rules between rows): the same padding above and below. The desktop
    // style's 10 / 4 split is made for ListViews (it pads the last item itself) and leaves a row off-centre between rules.
    readonly property real rowPadding: Kirigami.Units.mediumSpacing
    readonly property real gridRowGap: Kirigami.Units.gridUnit   // a cover grid: the last text line of a row to the next row's covers

    // Captions. Kirigami.Theme.smallFont comes from the platform theme's "smallest readable"
    // font, which off Plasma can be bigger than the body font (no theme: DejaVu 12 vs 9) or the
    // same (qt6ct): then captions are the body font at 85 %, so a subtitle is never bigger than its title.
    readonly property font smallFont: {
        const d = Kirigami.Theme.defaultFont, s = Kirigami.Theme.smallFont;
        if (s.pointSize > 0 && d.pointSize > 0 && s.pointSize < d.pointSize)
            return s;
        return Qt.font({ family: d.family, pointSize: Math.max(7, Math.round(d.pointSize * 8.5) / 10) });
    }

    // Loom ARC streams from far away: while a track is still loading, the play button shows it.
    function zoneLoading(z) { return Roon.arcMode && !!z && z.state === "loading"; }

    // Roon's transport (brooexposure Zone): Pause shows while playing or loading, enabled by IsPauseAllowed; otherwise
    // Play, enabled whenever there is something to play (play_sensitivity), not by IsPlayAllowed, which lands after the
    // state and greyed Play out for a moment on every pause.
    function zonePauses(z) { return !!z && (z.state === "playing" || z.state === "loading"); }
    function zonePlayable(z, np) {
        const mode = (z && z.mode) || "Track";
        return mode === "Channel" ? !!z.channel : mode === "AudioInputTrack" ? !!z.audioInput : mode === "AudioInputChannel" ? false : !!(np && np.title);
    }
    function formatTime(seconds) {
        if (seconds === undefined || seconds === null || seconds < 0 || isNaN(seconds))
            return "";
        const s = Math.floor(seconds % 60);
        const m = Math.floor(seconds / 60) % 60;
        const h = Math.floor(seconds / 3600);
        const ss = s < 10 ? "0" + s : "" + s;
        if (h > 0)
            return h + ":" + (m < 10 ? "0" + m : m) + ":" + ss;
        return m + ":" + ss;
    }
    // A list as a JS Array: one that comes from loomd is a QVariantList, which is only like one (Array.isArray says false). Anything else is [].
    function isList(v) { return !!v && typeof v === "object" && v.length !== undefined; }
    function listOf(v) { return isList(v) ? Array.prototype.slice.call(v) : []; }
    // "1 hr 5 min" / "42 min" (album and disc lengths).
    function queueLabel() {
        const qi = Roon.queueInfo || {};
        if (!Roon.currentZoneId || qi.lengthSecondsRemaining === undefined)
            return "Queue";
        return "Queue (" + formatTime(Math.max(0, Number(qi.lengthSecondsRemaining) - (Number(Roon.position) || 0))) + ")";
    }
    function lengthText(secs) {
        const h = Math.floor(secs / 3600), m = Math.round((secs % 3600) / 60);
        return h > 0 ? h + " hr " + m + " min" : m + " min";
    }
    // The queue as Roon's queue picker counts it: rows before the playing one ("previously queued") and after it ("upcoming").
    function queueCounts() {
        const m = Roon.queue;
        let previous = 0, upcoming = 0;
        for (let i = 0; i < m.count; i++) {
            const k = m.get(i).kind;
            if (k === "upcoming") upcoming++;
            else if (k === "played" || k === "skipped") previous++;
        }
        return { previous: previous, upcoming: upcoming };
    }
    function plural(n, one, many) {
        return n + " " + (n === 1 ? one : (many || one + "s"));
    }

    // A zone output's volume as Roon writes it: "Fixed" without volume control, "-20 dB" for dB
    // outputs, plain numbers otherwise. Outputs are flat: { hasVolume, volumeType, volume, min, max, step, muted }.
    function volumeText(output) {
        if (!output)
            return "";
        if (!output.hasVolume)
            return "Fixed";
        const v = Math.round(output.volume * 10) / 10;
        return output.volumeType === "db" ? v + " dB" : String(Math.round(output.volume));
    }
    function volumeIcon(output) {
        if (!output || !output.hasVolume)
            return "audio-volume-high";
        if (output.muted)
            return "audio-volume-muted";
        const f = (output.volume - output.min) / Math.max(1, output.max - output.min);
        return f < 0.34 ? "audio-volume-low" : f < 0.67 ? "audio-volume-medium" : "audio-volume-high";
    }
    // Roon's zone states, as words.
    function zoneStateText(state) {
        return ({ playing: "Playing", paused: "Paused", loading: "Loading…", stopped: "Stopped" })[state] || "Stopped";
    }

    // An album's PDF. Telling loomd lets it give the Core a picture of the first page, where the Core takes one and has none.
    function openDocument(url, id) {
        Qt.openUrlExternally(url);
        if (id && Roon.coreFeatures.auxFilePreview === true)
            Roon.muse("documentOpened", { id: String(id) });
    }

    // Any CJK in a string means it never gets a serif face (Roon does the same).
    readonly property var cjkPattern: /[\u1100-\u11FF\u2E80-\u2FDF\u3000-\u303F\u3040-\u30FF\u3100-\u312F\u3130-\u318F\u3190-\u31FF\u3200-\u32FF\u3300-\u33FF\u3400-\u4DBF\u4E00-\u9FFF\uA960-\uA97F\uAC00-\uD7FF\uF900-\uFAFF\uFE30-\uFE4F\uFF00-\uFFEF]|[\uD840-\uD87F][\uDC00-\uDFFF]/
    function hasCjk(text) {
        return !!text && cjkPattern.test(text);
    }

    // Roon's artist placeholder initials (brooexposure_BROKERPerformerLite.initials), as in DMS Ui.qml:
    // drop apostrophes, punctuation -> space, collapse spaces, upper-case, drop OF/THE/TO/FROM/A
    // (unless that leaves one of two words); one word = first + last char (a leading digit: the
    // first two), more words = first chars of the first and last word.
    readonly property var _punct: /[\u0021-\u0023\u0025-\u002A\u002C-\u002F\u003A\u003B\u003F\u0040\u005B-\u005D\u005F\u007B\u007D\u00A1\u00A7\u00AB\u00B6\u00B7\u00BB\u00BF\u2010-\u2027\u2030-\u2043\u2045-\u2051\u2053-\u205E\u3001-\u3003\u3008-\u3011\u3014-\u301F\u3030\u303D\u30A0\u30FB\uFE10-\uFE19\uFE30-\uFE52\uFE54-\uFE61\uFE63\uFE68\uFE6A\uFE6B\uFF01-\uFF03\uFF05-\uFF0A\uFF0C-\uFF0F\uFF1A\uFF1B\uFF1F\uFF20\uFF3B-\uFF3D\uFF3F\uFF5B\uFF5D\uFF5F-\uFF65]/
    readonly property var _digit: /[0-9\u0660-\u0669\u06F0-\u06F9\u0966-\u096F\uFF10-\uFF19]/
    readonly property var _space: /[\u0009-\u000D\u0020\u0085\u00A0\u1680\u2000-\u200A\u2028\u2029\u202F\u205F\u3000]/
    function _trim(s) {
        let a = 0, b = s.length;
        while (a < b && _space.test(s[a])) ++a;
        while (b > a && _space.test(s[b - 1])) --b;
        return s.substring(a, b);
    }
    function initials(name) {
        const src = _trim(name || "");
        const prep = puncOk => {
            let out = "";
            let space = false;
            for (let i = 0; i < src.length; ++i) {
                let c = src[i];
                if (c === "'")
                    continue;
                if (!puncOk && _punct.test(c))
                    c = " ";
                if (_space.test(c)) {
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
                return _trim(out);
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
            return _digit.test(w[0]) ? w.substring(0, 2) : w[0] + w[w.length - 1];
        }
        return words[0][0] + words[words.length - 1][0];
    }

    // Credit lines with Roon's "Show composer credits" (survey "Track credit lines", lab 2026-11-26):
    // "Performed by" only when the performers aren't the album artist; Less/Default show only that
    // line; More/Always add Composed, Arranged and Lyrics (Lyrics left out when it equals the composers).
    function sameKeys(a, b) {
        const x = (a || []).map(p => String(p.key)).sort().join("|");
        return x === (b || []).map(p => String(p.key)).sort().join("|");
    }
    function trackCredits(t, albumArtists) {
        const level = Roon.composerCredits;
        const performed = albumArtists !== undefined && sameKeys(t.performedBy, albumArtists) ? [] : (t.performedBy || []);
        const composed = t.composedBy || [];
        const lyrics = (t.lyricsBy || []).length && sameKeys(t.lyricsBy, composed) ? [] : (t.lyricsBy || []);
        if (level === "less" || level === "default")
            return { performed: performed, composed: [], arranged: [], lyrics: [] };
        return { performed: performed, composed: composed, arranged: t.arrangedBy || [], lyrics: lyrics };
    }
    // [{label, people}] for a now-playing info map (Now Playing, Credits page).
    function creditGroups(info) {
        const out = [];
        const add = (label, people) => { if ((people || []).length) out.push({ label: label, people: people }); };
        const c = trackCredits(info || {});
        add("Performed by", c.performed);
        add("Composed by", c.composed);
        add("Arranged by", c.arranged);
        add("Lyrics by", c.lyrics);
        return out;
    }

    // Editorial markdown (Wikipedia / TiVo) -> RichText HTML, as DMS Ui.formatEditorialHtml: headings,
    // lists, bold/italic/code, links coloured inline (markdown links ignore linkColor).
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
        const flush = () => { if (buf.length > 0) { blocks.push(buf); buf = []; } };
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
                const sz = hm[1].length <= 2 ? "1.14em" : "1.05em";
                html.push('<p style="margin-top:' + (i === 0 ? "0" : "14px") + '; margin-bottom:4px; font-weight:700; font-size:' + sz + ';">' + inlineFmt(hm[2]) + '</p>');
                continue;
            }
            if (b.every(l => /^\s*[-*+]\s+/.test(l))) {
                html.push('<ul style="margin-top:4px; margin-bottom:10px;">' + b.map(l => '<li>' + inlineFmt(l.replace(/^\s*[-*+]\s+/, "")) + '</li>').join("") + '</ul>');
                continue;
            }
            const joined = b.map(l => inlineFmt(l.trim())).filter(l => l !== "").join("<br/>");
            if (joined !== "")
                html.push('<p style="margin-top:0; margin-bottom:' + (i === blocks.length - 1 ? "0" : "10px") + ';">' + joined + '</p>');
        }
        return html.join("");
    }
}
