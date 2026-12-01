import QtQuick
import Loom

// A yes/no question: heading, message, Cancel and the confirm button.
DDialog {
    id: root
    property string message
    property string confirmText: "Yes"
    property string cancelText: "Cancel"
    property bool destructive: false
    signal confirmed

    StyledText {
        width: parent.width
        text: root.message
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    buttons: [
        DButton { variant: "text"; text: root.cancelText; onClicked: root.close() },
        DButton { variant: "filled"; text: root.confirmText; onClicked: { root.close(); root.confirmed(); } }
    ]
}
