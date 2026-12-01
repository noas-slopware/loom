import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's track grouping editor (win_albumizer). Placeholder until the wizard slice fills it.
SheetDialog {
    id: root
    function openFor(args) {
        Roon.muse("albumizerStart", args || ({}));
        open();
    }
    title: "Edit track grouping"
    standardButtons: Kirigami.Dialog.Close
    onClosed: Roon.muse("albumizerClear")
    Controls.Label { text: (Roon.albumizer && Roon.albumizer.summary) || "" }
}
