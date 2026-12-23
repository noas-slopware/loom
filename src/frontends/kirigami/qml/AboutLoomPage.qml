import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// About Loom (the app menu's "About Loom"), the KDE way: Kirigami Addons' FormCard.AboutPage.
FormCard.AboutPage {
    title: Roon.arcMode ? "About Loom ARC" : "About Loom"
    aboutData: ({
        displayName: Roon.arcMode ? "Loom ARC" : "Loom",
        productName: "loom",
        componentName: "loom",
        shortDescription: Roon.arcMode ? "Your Roon library on this device, at home or away." : "A native Roon remote for Linux.",
        homepage: "https://github.com/noas-slopware/loom",
        bugAddress: "https://github.com/noas-slopware/loom/issues",
        version: Qt.application.version,
        otherText: "Not made by or affiliated with Roon Labs.",
        authors: [{ name: "Noa Himesaka", task: "", emailAddress: "himesaka@noa.codes", webAddress: "https://github.com/NoaHimesaka1873", ocsUsername: "" }],
        credits: ([
            { name: "roon-api-reverse-engineering", task: "Protocol notes (MIT)", emailAddress: "", webAddress: "", ocsUsername: "" },
            { name: "deep-roon-mcp", task: "Protocol notes (Apache-2.0)", emailAddress: "", webAddress: "", ocsUsername: "" },
            { name: "rust-roon-api", task: "Protocol notes (MIT)", emailAddress: "", webAddress: "", ocsUsername: "" },
            { name: "Lucide", task: "App icon: Spool (ISC)", emailAddress: "", webAddress: "https://lucide.dev", ocsUsername: "" }
        ]).concat(Roon.arcMode ? [
            { name: "FFmpeg", task: "Decoding (LGPL-2.1-or-later)", emailAddress: "", webAddress: "https://ffmpeg.org", ocsUsername: "" },
            { name: "Apple Lossless Audio Codec", task: "ALAC decoding (Apache-2.0)", emailAddress: "", webAddress: "https://github.com/macosforge/alac", ocsUsername: "" },
            { name: "The SoX Resampler library", task: "Sample rate conversion (LGPL-2.1-or-later)", emailAddress: "", webAddress: "https://sourceforge.net/projects/soxr/", ocsUsername: "" },
            { name: "Bauer stereophonic-to-binaural DSP", task: "Crossfeed (MIT)", emailAddress: "", webAddress: "https://bs2b.sourceforge.net", ocsUsername: "" },
            { name: "PipeWire and alsa-lib", task: "Audio output (MIT, LGPL-2.1-or-later)", emailAddress: "", webAddress: "https://pipewire.org", ocsUsername: "" }
        ] : [
            { name: "raat-endpoint", task: "Built-in audio output (GPL-3.0-or-later)", emailAddress: "", webAddress: "https://github.com/noas-slopware/raat-endpoint", ocsUsername: "" }
        ]),
        translators: [],
        licenses: [{ name: "GNU General Public License v3.0 or later", text: "", spdx: "GPL-3.0-or-later" }],
        copyrightStatement: "© 2026 Noa Himesaka",
        desktopFileName: Roon.arcMode ? "codes.noa.LoomKirigami.Arc" : "codes.noa.LoomKirigami"
    })
}
