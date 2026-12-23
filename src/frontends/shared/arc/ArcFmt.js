.pragma library
// ARC's own words and lists for the pages only Loom ARC has (downloads, streaming quality, MUSE): the wire values arcd takes
// (docs/arcd-ipc.md) with ARC's names for them.

// ARC's streaming and download quality names (wire original, cd, lossyHigh, lossy).
const QUALITY = [
    { value: "original", text: "Original Format" },
    { value: "cd", text: "CD Quality" },
    { value: "lossyHigh", text: "Balanced" },
    { value: "lossy", text: "Bandwidth Optimized" },
];
function qualityName(v) { return (QUALITY.find(q => q.value === v) || { text: v || "" }).text; }

const LEVELING = [
    { value: "off", text: "Off" },
    { value: "auto", text: "Auto" },
    { value: "track", text: "Track" },
    { value: "album", text: "Album" },
];

// MUSE choices (docs/arc-protocol.md 19.1), in ARC's words.
const SRC_MODES = [
    { value: "for_compatibility_only", text: "For Compatibility Only" },
    { value: "max_pcm_rate", text: "Max PCM Rate" },
    { value: "max_pcm_rate_power_of_2", text: "Max PCM Rate (Power of 2)" },
    { value: "fixed_rate", text: "Fixed Rate" },
];
const SRC_FILTERS = [
    { value: "minimum_phase_precise", text: "Precise, Minimum Phase (default)" },
    { value: "minimum_phase_smooth", text: "Smooth, Minimum Phase" },
    { value: "linear_phase_precise", text: "Precise, Linear Phase" },
    { value: "linear_phase_smooth", text: "Smooth, Linear Phase" },
];
const DSD_FILTERS = [
    { value: "lowpass_30KHz", text: "Recommended (30kHz Low Pass Filter)" },
    { value: "lowpass_24KHz", text: "24kHz Low Pass Filter" },
    { value: "lowpass_50KHz", text: "50kHz Low Pass Filter" },
    { value: "unfiltered", text: "Unfiltered" },
];
const MODULATORS = [
    { value: "5th_order_clans", text: "5th order (CLANS) (default)" },
    { value: "7th_order_clans", text: "7th order (CLANS)" },
    { value: "5th_order", text: "5th order" },
    { value: "7th_order", text: "7th order" },
];
const HEADROOM = [
    { value: "auto", text: "Automatic" },
    { value: "manual", text: "Manual" },
    { value: "off", text: "Off" },
];
const DSD_STRATEGY = [
    { value: "convert_to_pcm", text: "Convert to PCM" },
    { value: "dop", text: "DSD over PCM v1.0 (DoP)" },
    { value: "dcs", text: "dCS DSD over PCM" },
    { value: "native", text: "Native DSD" },
];
const BAND_TYPES = [
    { value: "peak_dip", text: "Peak/Dip" },
    { value: "low_shelf", text: "Low shelf" },
    { value: "high_shelf", text: "High shelf" },
    { value: "low_pass", text: "Low pass" },
    { value: "high_pass", text: "High pass" },
    { value: "band_pass", text: "Band pass" },
    { value: "band_stop", text: "Band stop" },
];
function choiceText(list, v) { return (list.find(x => x.value === v) || { text: v || "" }).text; }
// Preset device icons (wire names) as Breeze icons.
const PRESET_ICONS = {
    headphones: "audio-headphones-symbolic", earbuds: "audio-headset-symbolic", speaker: "loom-speaker-symbolic", smartSpeaker: "loom-speaker-symbolic",
    car1: "car", car2: "car", usbDAC: "audio-card-symbolic", genericBluetooth: "preferences-system-bluetooth", usbDrive: "drive-removable-media-usb-symbolic",
    phone: "smartphone-symbolic", tablet: "tablet", chromecast: "video-television-symbolic", airplay: "network-wireless", hdmi: "video-television-symbolic", custom: "configure"
};
function presetIcon(name) { return PRESET_ICONS[name] || "loom-speaker-symbolic"; }
// The same as Material Symbols.
const PRESET_SYMBOLS = {
    headphones: "headphones", earbuds: "earbuds", speaker: "speaker", smartSpeaker: "nest_audio", car1: "directions_car", car2: "airport_shuttle",
    usbDAC: "graphic_eq", genericBluetooth: "bluetooth", usbDrive: "usb", phone: "smartphone", tablet: "tablet", chromecast: "cast", airplay: "airplay",
    hdmi: "settings_input_hdmi", custom: "tune"
};
function presetSymbol(name) { return PRESET_SYMBOLS[name] || "speaker"; }
// ConnectedButtonGroup / ChoiceField options from one of the lists above.
function options(list) { return list.map(x => ({ value: x.value, label: x.text })); }
// arcd's EQ bands in the words of shared/EqMath.js.
function graphBands(bands) {
    return (bands || []).map(b => ({ type: b.type === "peak_dip" || !b.type ? "equalize_frequency" : b.type, frequency: b.frequency, gainDb: Number(b.gain_db) || 0,
                                     q: Number(b.q) || 1, order: Math.max(1, Math.round((b.slope || 6) / 6)), enabled: b.is_enabled !== false }));
}
// ARC's five bands as they start.
function flatBands() {
    return [["low_shelf", 100], ["peak_dip", 200], ["peak_dip", 1000], ["peak_dip", 2000], ["high_shelf", 6000]]
        .map(x => ({ type: x[0], is_enabled: true, frequency: x[1], gain_db: 0, q: 1, slope: 6 }));
}
// What each MUSE block does.
const BLOCK_TITLES = { eq: "Equalizer", hpeq: "Headphone EQ", crossfeed: "Crossfeed", leveling: "Volume leveling", balance: "Balance",
                       src: "Sample rate conversion", dsd: "DSD", headroom: "Headroom management" };
const BLOCK_KEYS = { eq: "parametric_eq", hpeq: "headphone_eq", crossfeed: "crossfeed", leveling: "volume_leveling",
                     balance: "balance", src: "sample_rate_conversion", dsd: "dsd", headroom: "headroom_management" };
const BLOCK_HELP = {
    hpeq: "Curves from OPRA, an open community directory that corrects the sound of many headphone models.",
    crossfeed: "Lets a little of each channel into the other ear, like speakers in a room do. You hear it most in early stereo recordings.",
    leveling: "Plays everything at about the same loudness, from each track's measured level (EBU R128).",
    balance: "Turns one side down, to match your hearing or your headphones.",
    src: "When and how the sample rate is changed before the music goes out.",
    dsd: "How DSD is turned into PCM for an output that doesn't take DSD, or when another part of MUSE is on.",
    headroom: "Turns the signal down a little so that the equalizer and the rest of MUSE can't clip."
};
function switchable(block) { return ["eq", "hpeq", "crossfeed", "leveling", "balance"].indexOf(block) >= 0; }
// A block's line on the MUSE page; s: arc muse.settings.
function blockText(block, s) {
    const b = s[BLOCK_KEYS[block]] || {};
    switch (block) {
    case "eq": { const n = (b.bands || []).filter(x => x.is_enabled !== false).length; return n + (n === 1 ? " band" : " bands"); }
    case "hpeq": return ((b.product || {}).data || {}).name || "Select your headphones";
    case "crossfeed": return Math.round(b.frequency || 700) + " Hz · " + db(b.feed_level_db || 6, 1);
    case "leveling": return choiceText(LEVELING, b.mode || "auto");
    case "balance": { const g = b.channel_gain_db || [0, 0]; return "Left " + db(g[0], 1) + " · Right " + db(g[1], 1) + (b.mono_mode ? " · Mono" : ""); }
    case "src": return choiceText(SRC_MODES, b.mode);
    case "dsd": return choiceText(DSD_FILTERS, b.dsd_to_pcm_filter);
    case "headroom": return choiceText(HEADROOM, b.mode);
    }
    return "";
}
function db(v, digits) {
    v = Number(v) || 0;
    const d = digits === undefined ? 1 : digits;
    return (v > 0 ? "+" : "") + v.toFixed(d) + " dB";
}
function hz(v) {
    v = Number(v) || 0;
    return v >= 1000 ? (v / 1000).toFixed(v % 1000 === 0 ? 0 : 1) + " kHz" : Math.round(v) + " Hz";
}

// Smart Downloads (docs/arc-protocol.md 17.4): the fun line for a duration of music, ARC's 23 tiers, two texts each.
const FUN_TIERS = [
    [1, "🚗 Enough music for a drive from San Francisco to Palo Alto", "🚂 Enough music for a train journey from London to Oxford"],
    [2, "🚂 Enough music for a train journey from Washington DC to Philadelphia", "⛵️ Enough music for a sail from Porto to the Douro valley"],
    [4, "🧩 Enough music to complete a 1000-piece jigsaw puzzle", "🎒 Enough time for a 10 mile hike"],
    [8, "🛩️ Enough music for a flight from Paris to Mombasa", "🛩️ Enough music for a flight from New York to London"],
    [12, "🚂 Enough music for a train journey from Madrid to Marseille", "🛩️ Enough music for a flight from San Francisco to Tokyo"],
    [16, "🚗 Enough music for a drive from Vancouver to San Francisco", "🚂 Enough music for a train journey from Paris to Budapest"],
    [20, "🛩️ Enough time for the world's longest nonstop flight (New York to Singapore)", "🚗 Enough for a nonstop drive from Los Angeles to Chicago"],
    [24, "🚗 Enough music for a nonstop drive from Chicago to Phoenix", "🚗 Enough music for a nonstop drive from Berlin to Istanbul"],
    [48, "🛩️ Enough music for a hypothetical flight around the world", "🚗 Enough music for a drive from Rio de Janeiro to Asunción"],
    [72, "🚗 Enough music for a drive from Nordkapp to Gibraltar", "🏺 Enough music to learn the basics of pottery"],
    [96, "🚗 Enough music for a leisurely drive from Bogotá to Lima", "⛵️ Enough music for a sail from Los Angeles to Cabo San Lucas"],
    [120, "🚗 Enough music for a scenic drive from Scotland to Greece", "🧘🏽 Enough music to soundtrack a yoga retreat"],
    [144, "🏡 Enough time to build an elaborate treehouse", "🚂 Enough music to travel the entire Trans-Siberian Railway"],
    [168, "⛵️ Enough time for a sail across the Atlantic", "🚗 Enough music for a drive from Portugal to Siberia"],
    [336, "🏖️ Enough time for a long, well deserved vacation", "🤸🏼 Enough time to learn the basics of capoeira"],
    [504, "🎨 Enough time to get the gist of watercolor painting", "🗽 Enough time to weld a metal sculpture"],
    [720, "📖 Enough time to write a novella", "🥶 Enough time to get lost in Alaska"],
    [2160, "📝 Enough time to become pretty decent at forgery", "⛺️ Enough time to send your kids to summer camp"],
    [4320, "📖 Enough time to write your first great novel", "🚂 Enough time to traverse the entire global railway system"],
    [8760, "👟 Enough time to walk from Cape Town to Magadan, Russia", "🎤 Enough time to watch every Beatles show in Hamburg"],
    [17520, "🚗 Enough time to drive around the Earth multiple times", "🗣️ Enough time to become fluent in a new language"],
    [43800, "🌴 Enough time for a cork tree to mature for harvest", "👽 Enough time to fly to Mars and back"],
    [87600, "🕰️ Enough music for a lifetime", "🛸 Enough time to space travel to Pluto"],
];
// From the longest tier down, the first strictly shorter than the duration (else the first); one of its two texts.
function funLine(seconds, pick) {
    const h = (Number(seconds) || 0) / 3600;
    let tier = FUN_TIERS[0];
    for (let i = FUN_TIERS.length - 1; i >= 0; --i)
        if (FUN_TIERS[i][0] < h) {
            tier = FUN_TIERS[i];
            break;
        }
    return tier[1 + ((pick || 0) % 2)];
}
// "<N> days of music" (hours below a day, rounded up [impl]).
function durationOfMusic(seconds) {
    const h = Math.ceil((Number(seconds) || 0) / 3600);
    if (h < 24)
        return h + (h === 1 ? " hour of music" : " hours of music");
    const d = Math.ceil(h / 24);
    return d + (d === 1 ? " day of music" : " days of music");
}

// "1.2 GB"
function bytes(n) {
    n = Number(n) || 0;
    const units = ["B", "KB", "MB", "GB", "TB"];
    let i = 0;
    while (n >= 1000 && i < units.length - 1) {
        n /= 1000;
        ++i;
    }
    return (i === 0 ? n : n.toFixed(1)) + " " + units[i];
}

// ARC's app languages (Settings header), in their own names.
function uiLanguageName(code) {
    return ({ en: "English", de: "Deutsch", fr: "Français", nl: "Nederlands", pl: "Polski", sv: "Svenska", no: "Norsk",
              ru: "Русский", it: "Italiano", hu: "Magyar", "zh-hans": "简体中文", ja: "日本語", ko: "한국어", es: "Español",
              "zh-hant": "繁體中文", pt: "Português Brasileiro" })[code] || code;
}
