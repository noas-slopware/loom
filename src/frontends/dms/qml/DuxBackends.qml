import QtQuick
import QtCore
import Loom
import qs.DCommon.Common as DC

// What dux-qml-common asks its host for: colours, type and shape (Theme), the shell's look settings, its log and its cache.
Item {
    id: root
    visible: false

    Binding { target: Theme; property: "textScale"; value: Ui.textScale }
    // Off means no tooltip on hover; one for a button reached with the keyboard still shows.
    Binding { target: Theme; property: "tooltipDelay"; value: Ui.tooltips ? 400 : 2147483647 }
    Binding { target: DC.Style; property: "theme"; value: Theme }
    Binding { target: DC.Style; property: "settings"; value: Theme.shellSettings }
    Binding { target: DC.Log; property: "backend"; value: log }
    Binding { target: DC.Paths; property: "backend"; value: paths }

    QtObject {
        id: log
        function scoped(module) {
            const say = write => (...args) => write("dux: " + module + ": " + args.join(" "));
            return { debug: say(console.debug), info: say(console.info), warn: say(console.warn), error: say(console.error), fatal: say(console.error) };
        }
    }
    // Loom's own cache, never the shell's.
    QtObject {
        id: paths
        readonly property bool ready: true
        readonly property url xdgCache: StandardPaths.writableLocation(StandardPaths.CacheLocation)
        readonly property url imagecache: xdgCache + "/dux-images"
        function stringify(path) {
            const raw = path.toString();
            try {
                return decodeURIComponent(raw);
            } catch (e) {
                return raw;
            }
        }
        function strip(path) { return stringify(path).replace("file://", ""); }
        function resolveIconPath(iconName) { return ""; }
        function copyPathToClipboard(path) { }
    }
}
