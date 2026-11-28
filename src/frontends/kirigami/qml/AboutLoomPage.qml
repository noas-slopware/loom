import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard

// About Loom (the app menu's "About Loom"), the KDE way: Kirigami Addons' FormCard.AboutPage.
FormCard.AboutPage {
    title: "About Loom"
    aboutData: ({
        displayName: "Loom",
        productName: "loom",
        componentName: "loom",
        shortDescription: "A native Roon remote for Linux, for Plasma and Plasma Mobile.",
        homepage: "",
        bugAddress: "",
        version: Qt.application.version,
        otherText: "",
        authors: [{ name: "Noa Himesaka", task: "", emailAddress: "himesaka@noa.codes", webAddress: "", ocsUsername: "" }],
        credits: [],
        translators: [],
        licenses: [{ name: "GNU General Public License v3.0 or later", text: "", spdx: "GPL-3.0-or-later" }],
        copyrightStatement: "© Noa Himesaka",
        desktopFileName: "codes.noa.LoomKirigami"
    })
}
