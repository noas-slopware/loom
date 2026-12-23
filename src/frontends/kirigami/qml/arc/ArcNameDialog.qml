import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// One name to type: a new MUSE preset, its new name, a saved EQ.
SheetDialog {
    id: root
    property string actionText: "Create"
    property string actionIcon: "list-add"
    property var done: null
    function ask(title, action, icon, name, then) {
        root.title = title;
        actionText = action;
        actionIcon = icon;
        field.text = name || "";
        done = then;
        open();
    }
    function accept_() {
        const t = field.text.trim();
        if (t === "")
            return;
        close();
        if (done)
            done(t);
    }
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onOpened: { field.forceActiveFocus(); field.selectAll(); }
    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: root.actionText; icon.name: root.actionIcon; enabled: field.text.trim() !== ""; onTriggered: root.accept_() }
    ]
    Controls.TextField { id: field; placeholderText: "Preset name"; onAccepted: root.accept_() }
}
