import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// What a dialog or a sheet lays over the window, in the library's scrim. The overlay turns its opacity.
Rectangle {
    color: Style.withAlpha(Style.backdropColor, Style.scrimAlpha)
    Behavior on opacity {
        enabled: !Style.reduceMotion
        DAnim {
            duration: Style.expressiveDurations.expressiveEffects
            easing.bezierCurve: Style.expressiveCurves.expressiveEffects
        }
    }
}
