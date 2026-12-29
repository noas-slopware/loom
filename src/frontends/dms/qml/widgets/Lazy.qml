import QtQuick
import QtQuick.Controls.Basic

// A dialog or panel that is made when it is first needed and kept from then on. Most dialogs are never opened in a run,
// and all of them together are far more than the window itself.
//     Lazy { id: exportDlg; ExportDialog { onToast: ... } }
// get() makes it and returns it: exportDlg.get().openFor(...). `item` is null until then, `shown` is whether it is open.
// `due` makes it as soon as it turns true, for the ones Roon opens by itself.
// The body has a scope of its own: its ids aren't seen outside, and one with the holder's id means the dialog in there.
Loader {
    id: root
    default property Component dialog
    property bool due: false
    readonly property bool shown: !!item && item.visible
    function get() { active = true; return item; }
    active: false
    sourceComponent: dialog
    // A panel opens at the item it is written in, not at this one, which has no size.
    onLoaded: if (item instanceof Popup && (!item.parent || item.parent === root)) item.parent = root.parent
    onDueChanged: if (due) active = true
    Component.onCompleted: if (due) active = true
}
