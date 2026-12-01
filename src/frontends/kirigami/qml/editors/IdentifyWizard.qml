import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's metadata wizard (win_metadata_wizard, album Options: identify). Placeholder until the wizard slice fills it.
SheetDialog {
    id: root
    property string albumOid: ""
    function openFor(oid) {
        albumOid = String(oid || "");
        Roon.muse("identifyStart", { oid: albumOid });
        open();
    }
    title: "Identify album"
    standardButtons: Kirigami.Dialog.Close
    onClosed: Roon.muse("identifyClear")
    Controls.Label { text: (Roon.identify && Roon.identify.status) || "" }
}
