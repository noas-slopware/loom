import QtQuick
import QtQuick.Controls as Controls
import LoomKirigami

// Compatibility shim: the old custom pill is now the native button (Breeze or whatever QStyle is
// active). primary = highlighted (Roon's main action), subtle = flat. New code: use
// Controls.Button / Controls.ToolButton directly.
Controls.Button {
    property string iconName: ""
    property bool primary: false
    property bool subtle: false
    property bool onDark: false
    property bool compactSize: false
    icon.name: iconName
    highlighted: primary
    flat: subtle
}
