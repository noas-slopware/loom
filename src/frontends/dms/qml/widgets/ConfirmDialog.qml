import QtQuick
import Loom
import qs.DCommon.Common

// A yes/no question: heading, message, Cancel and the confirm button.
LoomDialog {
    id: root
    property string message
    property string confirmText: "Yes"
    property string cancelText: "Cancel"
    property bool destructive: false
    signal confirmed

    LineText {
        width: parent.width
        text: root.message
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    buttons: [
        LoomButton { variant: "text"; text: root.cancelText; onClicked: root.close() },
        LoomButton { variant: "filled"; text: root.confirmText; onClicked: { root.close(); root.confirmed(); } }
    ]
}
