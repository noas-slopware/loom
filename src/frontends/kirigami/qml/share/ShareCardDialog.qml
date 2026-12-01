import QtQuick
import LoomKirigami

// Roon's "Share..." image cards (dialog_share_album / _track / _artist). An Item that holds the card's form (ShareCardForm)
// and Roon's share error dialog (dialog_share_error, which opens by itself when a share link says the content is not
// available), so the second one is alive while the form is closed. openFor(kind, oid) opens the card.
Item {
    id: host
    function openFor(kind, oid) { form.openFor(kind, oid); }
    function shotLeave() { form.shotLeave(); }
    function shotRating() { form.shotRating(); }
    function shotLyrics() { form.shotLyrics(); }
    function shotFullscreen() { form.shotFullscreen(); }
    function shotPicker(which) { form.shotPicker(which); }

    ShareCardForm { id: form }
    ShareErrorDialog { id: shareError }
}
