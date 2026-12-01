import QtQuick
import LoomKirigami

// Roon's label page (DT-129): a click on a label name opens the album browser with the Focus "Label" set to that
// label ("Label" is a Match-any column in Roon's focus defaults). Main.openLabel and the loom://label/<name> link end here.
QtObject {
    function open(name) {
        if (!name || !Router.window)
            return null;
        const it = Router.window.showPage("albums");
        Roon.setAlbumsView(Object.assign({}, Roon.albumsView || {}, { focus: [{ column: "labels", id: String(name), text: String(name), exclude: false }] }));
        if (it && it.openFocus)
            it.openFocus();
        return it;
    }
}
