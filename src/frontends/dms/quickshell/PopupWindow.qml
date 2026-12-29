import QtQuick
import QtQuick.Templates as T

// Quickshell's PopupWindow for what dux-qml-common does with it: a see-through popup covering its window, placed at
// anchor.window's top left. Here it lives in that window's overlay instead of being a surface of its own.
T.Popup {
    id: root

    property color color: "transparent"
    property bool grabFocus: false
    readonly property PopupAnchor anchor: PopupAnchor {}

    parent: anchor.window ? anchor.window.contentItem : null
    x: 0
    y: 0
    width: implicitWidth
    height: implicitHeight
    padding: 0
    margins: -1
    modal: false
    focus: true
    closePolicy: T.Popup.NoAutoClose
    background: Rectangle { color: root.color }
}
