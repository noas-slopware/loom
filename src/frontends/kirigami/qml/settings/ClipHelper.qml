import QtQuick
import LoomKirigami

// Copies text to the clipboard through a hidden TextEdit (QML has no clipboard object) and says so with
// Roon's "Copied to clipboard" alert.
TextEdit {
    id: root
    visible: false
    function copyText(value, alertTitle) {
        root.text = String(value);
        root.selectAll();
        root.copy();
        if (Router.window)
            Router.window.showPassiveNotification((alertTitle ? alertTitle + ": " : "") + "Copied to clipboard");
    }
}
