import QtQuick
import QtQuick.Templates as T
import qs.DCommon.Common
import qs.DCommon.Widgets

// The library's search field at the height of a page's buttons. edited() is the user's own typing or the clear button
// (textEdited() also reports text set by the page).
DSearchField {
    id: root
    signal edited
    readonly property T.TextField input: Array.from(children).find(c => c instanceof T.TextField) ?? null
    width: 220
    fieldHeight: Style.buttonHeightXS
    topPadding: 0
    bottomPadding: 0
    leftIconSize: Style.iconSizeSmall
    placeholderText: "Filter"
    onCleared: edited()
    Connections { target: root.input; function onTextEdited() { root.edited(); } }
}
