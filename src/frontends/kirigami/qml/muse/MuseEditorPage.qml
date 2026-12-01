import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// A MUSE filter's editor as its own page (phone widths): the filter's name in the header, the
// editor below, the back arrow returns to the list.
Kirigami.ScrollablePage {
    id: page
    property string itemOid: ""
    readonly property var dsp: Roon.zoneDsp || ({})
    readonly property var item: (dsp.items || []).find(i => i.oid === itemOid) || null
    property var navArgs: ({})
    title: item ? item.title : "MUSE"

    function load() { Roon.loadZoneDsp(); }
    MuseDialogs { id: dlg }
    MuseEditor {
        width: page.width - Kirigami.Units.largeSpacing * 4
        itemOid: page.itemOid
        showTitle: false
        dlg: dlg
    }
}
