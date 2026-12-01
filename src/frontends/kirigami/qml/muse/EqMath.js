.pragma library

// Parametric EQ maths for the response graph: RBJ biquads for peak/dip, shelves, band pass and
// band stop, Butterworth magnitude for low/high pass (Roon's "Slope" = order x 6 dB/octave).
// Evaluated at 48 kHz; the graph is a picture of the shape, the Core does the filtering.

var FS = 48000;
var MIN_F = 20, MAX_F = 22000, MIN_G = -24, MAX_G = 24, MIN_Q = 0.01, MAX_Q = 100, MIN_PRE = -12, MAX_PRE = 12;

// Roon's band types in its picker order (popup_filter_type_picker), with its names and descriptions verbatim.
var TYPES = [
    { value: "equalize_frequency", label: "Peak/dip", gain: true, q: true, slope: false,
      desc: "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters." },
    { value: "high_shelf", label: "High shelf", gain: true, q: true, slope: false,
      desc: "Adjust the loudness of high frequencies, without adjusting lower frequencies." },
    { value: "low_shelf", label: "Low shelf", gain: true, q: true, slope: false,
      desc: "Adjust the loudness of low frequencies, without adjusting higher frequencies." },
    { value: "high_pass", label: "High pass", gain: false, q: false, slope: true,
      desc: "Preserve high frequencies and attenuate low frequencies." },
    { value: "low_pass", label: "Low pass", gain: false, q: false, slope: true,
      desc: "Preserve low frequencies and attenuate high frequencies." },
    { value: "band_pass", label: "Band Pass", gain: false, q: true, slope: false,
      desc: "Preserve a segment of the frequency range while attenuating higher and lower frequencies" },
    { value: "band_stop", label: "Band stop", gain: false, q: true, slope: false,
      desc: "Severely attenuate part of the frequency range, without affecting higher or lower frequencies. Steep band-stop filters are sometimes referred to as \"notch\" filters." }
];

function typeInfo(t) {
    for (var i = 0; i < TYPES.length; i++)
        if (TYPES[i].value === t)
            return TYPES[i];
    return TYPES[0];
}

function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }

function magDb(b0, b1, b2, a0, a1, a2, w) {
    var cw = Math.cos(w), sw = Math.sin(w), c2 = Math.cos(2 * w), s2 = Math.sin(2 * w);
    var nr = b0 + b1 * cw + b2 * c2, ni = -(b1 * sw + b2 * s2);
    var dr = a0 + a1 * cw + a2 * c2, di = -(a1 * sw + a2 * s2);
    var d = dr * dr + di * di;
    if (d <= 0) return 0;
    return 10 * Math.log((nr * nr + ni * ni) / d) / Math.LN10;
}

// dB of one enabled band at frequency f.
function bandDb(band, f) {
    var fc = clamp(Number(band.frequency) || 1000, MIN_F, MAX_F);
    var g = Number(band.gainDb) || 0;
    var q = clamp(Number(band.q) || 1, MIN_Q, MAX_Q);
    var type = band.type;
    var w0 = 2 * Math.PI * Math.min(fc, FS / 2 - 1) / FS;
    var w = 2 * Math.PI * Math.min(f, FS / 2 - 1) / FS;
    var cw = Math.cos(w0), sw = Math.sin(w0);
    var alpha = sw / (2 * q);
    var A = Math.pow(10, g / 40);
    if (type === "equalize_frequency")
        return magDb(1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A, w);
    if (type === "low_shelf") {
        var s = 2 * Math.sqrt(A) * alpha;
        return magDb(A * ((A + 1) - (A - 1) * cw + s), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - s),
                     (A + 1) + (A - 1) * cw + s, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - s, w);
    }
    if (type === "high_shelf") {
        var s2 = 2 * Math.sqrt(A) * alpha;
        return magDb(A * ((A + 1) + (A - 1) * cw + s2), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - s2),
                     (A + 1) - (A - 1) * cw + s2, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - s2, w);
    }
    if (type === "low_pass" || type === "high_pass") {
        var n = clamp(Math.round(Number(band.order) || 1), 1, 6);
        var r = type === "low_pass" ? f / fc : fc / f;
        return -10 * Math.log(1 + Math.pow(r, 2 * n)) / Math.LN10;
    }
    if (type === "band_pass")
        return magDb(alpha, 0, -alpha, 1 + alpha, -2 * cw, 1 - alpha, w);
    if (type === "band_stop")
        return magDb(1, -2 * cw, 1, 1 + alpha, -2 * cw, 1 - alpha, w);
    return 0;
}

function totalDb(bands, preGain, f) {
    var db = Number(preGain) || 0;
    for (var i = 0; i < bands.length; i++)
        if (bands[i].enabled)
            db += bandDb(bands[i], f);
    return db;
}

// A new band: Roon's defaults for the chosen type; fields the type doesn't use stay null.
function defaults(type, frequency) {
    var info = typeInfo(type);
    return {
        type: info.value,
        frequency: frequency || 1000,
        gainDb: info.gain ? 0 : null,
        q: info.q ? 1 : null,
        order: info.slope ? 1 : null,
        enabled: true
    };
}

// The same band with another type: keeps frequency and enabled, fills what the new type needs.
function retype(band, type) {
    var d = defaults(type, band.frequency);
    var out = { type: d.type, frequency: band.frequency, enabled: band.enabled };
    out.gainDb = d.gainDb === null ? null : (band.gainDb === null || band.gainDb === undefined ? 0 : band.gainDb);
    out.q = d.q === null ? null : (band.q === null || band.q === undefined ? 1 : band.q);
    out.order = d.order === null ? null : (band.order === null || band.order === undefined ? 1 : band.order);
    return out;
}

function freqText(f) {
    f = Number(f);
    if (f >= 1000) {
        var k = f / 1000;
        return (Math.abs(k - Math.round(k)) < 0.005 ? String(Math.round(k)) : k.toFixed(2).replace(/0+$/, "").replace(/\.$/, "")) + " kHz";
    }
    return (Math.abs(f - Math.round(f)) < 0.005 ? String(Math.round(f)) : f.toFixed(1)) + " Hz";
}
