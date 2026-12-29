import QtQuick
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// A text of a Year On Record page: a string or rich runs, wrapped, never cut. `k` is the page (YorPage: scale and colours).
Text {
    id: root
    property var k
    property var value: ""
    property real px: 16
    property bool display: false   // the display face; any CJK in the text makes all of it sans
    property bool quiet: false
    property bool strong: false
    property color tint: quiet ? k.c.soft : k.c.fg
    readonly property string plainText: k.card ? Y.mine(Y.plain(value)) : Y.plain(value)
    readonly property bool rich: typeof value !== "string" && !!value

    visible: plainText !== ""
    text: { const t = rich ? Y.html(value, String(k.c.accent)) : plainText; return display && !rich ? Y.whole(t) : t; }
    textFormat: rich ? Text.StyledText : Text.PlainText
    color: tint
    font.family: display ? Ui.displayFamily(plainText) : Style.fontFamily
    font.weight: display ? Ui.displayWeight(plainText) : strong ? Style.fontWeightBold : Style.fontWeight
    font.pixelSize: Math.max(1, k.f(px * (display ? Y.shrink(plainText, Ui.hasCjk(plainText)) : 1)))
    lineHeight: display && !Ui.hasCjk(plainText) ? 0.8 : 1.08
    wrapMode: Text.Wrap
    renderType: k.card || font.pixelSize > 24 ? Text.QtRendering : Text.NativeRendering
    Accessible.role: Accessible.StaticText
    Accessible.name: plainText
}
