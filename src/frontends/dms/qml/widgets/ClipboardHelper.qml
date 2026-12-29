import QtQuick
import Loom

// QML has no clipboard of its own: an invisible TextEdit selects its text and copies it.
Item {
    id: root
    visible: false
    function copy(text) {
        edit.text = text;
        edit.selectAll();
        edit.copy();
    }
    TextEdit { id: edit; visible: false }
}
