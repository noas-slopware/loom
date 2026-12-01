import QtQuick
import Loom

// Roon's album metadata column (albummetadata, the album page and Now Playing's Review page):
// Length, Type, Format (an explicit mark when it has explicit content), Dynamic range (rounded,
// only when set), Version, Released, Originally released, Recorded, Added, Duplicate.
QtObject {
    // Roon's label__album_length_*: "N seconds", "1 second", "N minutes", "Xhr Ymin", "N hours".
    function lengthText(s) {
        s = Math.round(s || 0);
        if (s < 60) return s === 1 ? "1 second" : s + " seconds";
        const m = Math.round(s / 60);
        if (m < 60) return m === 1 ? "1 minute" : m + " minutes";
        const h = Math.floor(s / 3600), mm = Math.round((s % 3600) / 60);
        return mm === 0 ? (h === 1 ? "1 hour" : h + " hours") : h + "hr " + mm + "min";
    }
    function recorded(a) {
        if (!a.recordingStartDate && !a.recordingEndDate) return "";
        if (!a.recordingEndDate || a.recordingEndDate === a.recordingStartDate) return a.recordingStartDate || a.recordingEndDate;
        return (a.recordingStartDate ? a.recordingStartDate + " - " : "") + a.recordingEndDate;
    }
    function facts(a) {
        a = a || {};
        const out = [];
        const add = (label, value) => { if (value !== undefined && value !== null && String(value) !== "") out.push({ label: label, value: String(value) }); };
        add("Length", a.lengthSeconds ? lengthText(a.lengthSeconds) : "");
        add("Type", a.typeLine || "");
        // The source mark first (Roon draws the TIDAL / Qobuz / KKBOX icon), then the format and the explicit mark.
        const src = ({ tidal: "TIDAL", qobuz: "Qobuz", kkbox: "KKBOX", nugs: "nugs" })[a.source] || "";
        add("Format", (src ? src + " · " : "") + (a.formatLong || a.formatName || a.formatString || "") + (a.explicit ? " · Explicit" : ""));
        add("Dynamic range", a.loudnessRange !== undefined && a.loudnessRange !== null && a.loudnessRange > 0 ? String(Math.round(a.loudnessRange)) : "");
        add("Version", a.version || "");
        add("Released", a.releaseDate || "");
        add("Originally released", a.originalReleaseDate && a.originalReleaseDate !== a.releaseDate ? a.originalReleaseDate : "");
        add("Recorded", recorded(a));
        add("Added", a.added || "");
        if (a.isDuplicate) add("Duplicate", "Duplicate");
        return out;
    }
}
