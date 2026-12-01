import QtQuick
import LoomKirigami

// Roon's album texts: label__album_length_*, label__quality_text, label__source_text, label__n_tracks.
QtObject {
    id: fmt

    // "N seconds" / "1 second", "N minutes", "N hours", "Xhr Ymin" (short: "N sec", "N min", "N hrs").
    function length(secs, short) {
        const s = Math.max(0, Math.round(Number(secs) || 0));
        if (s < 60)
            return short ? s + " sec" : s + (s === 1 ? " second" : " seconds");
        if (s < 3600) {
            const m = Math.round(s / 60);
            return short ? m + " min" : m + (m === 1 ? " minute" : " minutes");
        }
        const h = Math.floor(s / 3600), m = Math.round((s % 3600) / 60);
        if (m === 0 || m === 60) {
            const hh = h + (m === 60 ? 1 : 0);
            return short ? hh + " hrs" : hh + (hh === 1 ? " hour" : " hours");
        }
        return h + "hr " + m + "min";
    }

    // label__quality_text for a format string such as "FLAC 44/16" or "MP3 ~256kbps".
    function quality(format) {
        const f = String(format || "");
        if (/MQA/i.test(f))
            return "MQA";
        if (/DSD|DSF|DFF/i.test(f))
            return "DSD";
        if (/~\d+\s*kbps|MP3|AAC|OGG|WMA|lossy/i.test(f))
            return "Lossy";
        const m = f.match(/(\d+(?:\.\d+)?)\s*(?:\/|kHz)\s*(\d+)?/i);
        if (m) {
            const rate = Number(m[1]), bits = Number(m[2] || 16);
            return rate > 48 || bits > 16 ? "Hi-Res" : "CD Quality";
        }
        return "";
    }

    // "1 song" / "N songs" (the disc header).
    function songs(n) { return n + (n === 1 ? " song" : " songs"); }

    function sourceText(source) {
        return ({ tidal: "TIDAL", qobuz: "Qobuz", kkbox: "KKBOX", nugs: "nugs" })[source] || "";
    }
    function sourceIcon(source) {
        return ({ tidal: "tidal", qobuz: "qobuz", kkbox: "kkbox", nugs: "nugs" })[source] || "";
    }
}
