import QtQuick
import Loom

// Material Symbols Rounded by ligature name, with the variable axes DMS's DIcon uses.
Text {
    id: root
    property string name
    property real size: Ui.iconSize
    property bool filled: false
    property int weight: filled ? 500 : 400

    text: name
    color: Theme.onSurfaceVariant
    font.family: Theme.iconFontFamily
    font.pixelSize: Math.round(size)
    font.hintingPreference: Font.PreferNoHinting
    font.variableAxes: {
        "FILL": root.filled ? 1 : 0,
        "GRAD": Theme.isLight ? 0 : -25,
        "opsz": 24,
        "wght": root.weight
    }
    width: Math.round(size)
    height: Math.round(size)
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText
    // Distance-field glyphs ignore the variable FILL axis; DMS renders icons natively too.
    renderType: Text.NativeRendering
}
