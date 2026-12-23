import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// The look of one Year On Record page: its measures (a page is drawn for the window it is in, a share card for its own
// 1080 px canvas, so everything is a multiple of `k`) and its colours, made from the main colour of the page's cover art.
QtObject {
    id: st
    required property Item theme           // the item whose colour set the page uses
    property bool card: false              // a share card: lists end where the picture does, no buttons
    property bool wide: false              // two columns
    property real k: 1
    property string art: ""                // the picture the colour comes from; "" = the theme's highlight colour
    property int loading: 0                // covers still on their way (a card waits for them)

    function px(n) { return Math.round(n * k); }
    readonly property int body: px(wide ? 17 : 16)
    readonly property int small: px(wide ? 14 : 13)
    readonly property int title: px(wide ? 38 : 28)
    readonly property int radius: px(5)

    // A name set as big as it can be: long ones get smaller steps, CJK counts double. Nothing is ever cut off.
    function fit(size, text, chars) {
        const t = String(text || "");
        let n = 0;
        for (const c of t)
            n += Ui.hasCjk(c) ? 1.8 : 1;
        return Math.round(px(size) * Math.max(0.42, Math.min(1, Math.sqrt(chars / Math.max(1, n)))));
    }

    // ---- colours
    readonly property color base: theme.Kirigami.Theme.backgroundColor
    readonly property color fg: theme.Kirigami.Theme.textColor
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(base) === Kirigami.ColorUtils.Dark
    readonly property color dim: mix(base, fg, 0.68)
    readonly property color faint: mix(topTint, fg, 0.1)
    readonly property color seed: cover.found ? cover.color : theme.Kirigami.Theme.highlightColor
    readonly property bool ready: loading === 0 && !cover.loading
    readonly property color accent: {
        const h = Math.max(0, seed.hslHue), s = Math.max(0.5, Math.min(0.85, seed.hslSaturation * 1.2));
        const bg = mix(base, Qt.hsla(h, s, 0.5, 1), 0.2);
        let l = dark ? 0.66 : 0.44;
        for (let i = 0; i < 24 && contrast(Qt.hsla(h, s, l, 1), bg) < 4.6; i++)
            l += dark ? 0.015 : -0.015;
        return Qt.hsla(h, s, l, 1);
    }
    readonly property color second: mix(base, accent, 0.45)     // the other half of a pair (streaming beside files)
    readonly property color ink: contrast("#ffffff", accent) >= contrast("#17181a", accent) ? "#ffffff" : "#17181a"
    readonly property color topTint: mix(base, accent, card ? 0.30 : 0.20)
    readonly property color bottomTint: mix(base, accent, 0.05)

    function mix(a, b, t) { return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1); }
    function lum(c) {
        const f = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
    }
    function contrast(a, b) {
        const x = lum(Qt.color(a)), y = lum(Qt.color(b));
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
    }

    readonly property CoverColor cover: CoverColor {
        source: {
            Roon.artBase;
            return st.art.startsWith("data:") ? st.art : st.art !== "" ? Roon.artUrl(st.art, 300) : "";
        }
    }

    // {t, s} runs or a plain text as StyledText: numbers and names stand out in the page's colour.
    function html(v) {
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        if (!v)
            return "";
        if (typeof v === "string")
            return esc(v);
        let out = "";
        for (let i = 0; i < v.length; i++) {
            const r = v[i];
            out += r.s ? "<font color=\"" + accent + "\"><b>" + esc(r.t) + "</b></font>" : esc(r.t);
        }
        return out;
    }
    function plain(v) {
        if (!v || typeof v === "string")
            return v || "";
        let out = "";
        for (let i = 0; i < v.length; i++)
            out += v[i].t;
        return out;
    }
}
