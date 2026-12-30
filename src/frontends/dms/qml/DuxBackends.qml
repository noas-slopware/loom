import QtQuick
import QtCore
import Loom
import qs.DCommon.Common as DC
import "../../qs/DCommon/Common/Contrast.js" as Contrast
import "../../qs/DCommon/Common/Tonal.js" as Tonal

// What dux-qml-common asks its host for: colours, type and shape (Theme), the shell's look settings, its log and its cache.
Item {
    id: root
    visible: false

    Binding { target: Theme; property: "textScale"; value: Ui.textScale }
    // Off means no tooltip on hover; one for a button reached with the keyboard still shows.
    Binding { target: Theme; property: "tooltipDelay"; value: Ui.tooltips ? 400 : 2147483647 }
    Binding { target: DC.Style; property: "theme"; value: Theme }
    Binding { target: DC.Style; property: "settings"; value: Theme.shellSettings }
    Binding { target: Theme; property: "containers"; value: root.containers }
    Binding { target: DC.Log; property: "backend"; value: log }
    Binding { target: DC.Paths; property: "backend"; value: paths }

    // The shell's Common/Theme.qml: the primary container is a soft step off the surface in the accent's hue, the other two
    // step away from any surface they would blend into, and a container's own text gives way where it no longer reads.
    readonly property var containers: {
        const s = DC.Style, light = s.lightSurfaces;
        const surfaces = [s.hostSurface, s.cardSurface, s.chipSurface, light ? Tonal.dropTone(s.hostSurface, Tonal.LIGHT_RECESS_DROP) : s.hostSurface];
        const inks = [s.surfaceText, s.surface, s.contrastLight, s.contrastDark];
        const role = name => Theme.color(name);
        const text = (container, own) => Contrast.readableOn(container, [role(own)].concat(inks));
        const tint = Tonal.defaultTint(s.surfaceContainer) * (Theme.shellSettings.containerSaturation ?? 100) / 100;
        const primary = Tonal.softContainer(s.primary, light ? s.hostSurface : s.surfaceContainer, tint);
        const secondary = Tonal.standApart(role("secondary_container"), surfaces, 1.15);
        const tertiary = Tonal.standApart(role("tertiary_container"), surfaces, 1.15);
        return {
            primaryContainer: primary, onPrimaryContainer: text(primary, "on_primary_container"),
            secondaryContainer: secondary, onSecondaryContainer: text(secondary, "on_secondary_container"),
            tertiaryContainer: tertiary, onTertiaryContainer: text(tertiary, "on_tertiary_container")
        };
    }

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
