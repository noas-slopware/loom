pragma Singleton
import QtQuick
import QtCore
import LoomKirigami

// Settings > Setup rows that Roon keeps per client and that ClientPrefs (C++) has no property for yet:
// "Show hover tooltips" and the language. Remembered with the window's settings. A control asks
// `ClientOptions.tooltips` before it shows a hover tooltip; restart() relaunches Loom when ClientPrefs
// has a restart(), else it quits (the user starts Loom again).
QtObject {
    id: root
    readonly property var store: Settings {
        category: "clientoptions"
        property bool showHoverTooltips: true
        property string language: "en"
    }
    property bool tooltips: store.showHoverTooltips
    function setTooltips(on) { store.showHoverTooltips = on; }
    // Roon's `$languages`: [{ code, name }] (native display name, " *" for beta languages). Loom's own text is
    // English only, so this is the one entry until translations exist.
    readonly property var languages: [{ code: "en", name: "English" }]
    property string language: store.language
    function setLanguage(code) { store.language = code; }
    function restart() {
        if (typeof ClientPrefs["restart"] === "function")
            ClientPrefs["restart"]();
        else
            Qt.quit();
    }
}
