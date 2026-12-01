import QtQuick
import Loom

// An album's images (Roon's image gallery, popup_image_info): every image the Core has for the album, one big, the rest as
// thumbnails. "Set as album cover" asks Roon's own question first, then albumSetMainImage; the gallery reloads and the album
// updates itself. The data is loomd's `albumImages` prop (docs: Item menus, New calls).
DDialog {
    id: root
    property string albumOid: ""
    property string albumTitle: ""
    // The gallery loomd keeps for this album (the prop still holds the last one until albumImagesClear lands).
    readonly property var g: Roon.albumImages && String(Roon.albumImages.oid || "") === albumOid ? Roon.albumImages : ({})
    readonly property var images: g.images || []
    property int picked: 0
    readonly property var current: images.length > 0 ? images[Math.min(picked, images.length - 1)] : null
    dialogWidth: 560
    heading: albumTitle !== "" ? albumTitle : "Album images"
    function openFor(oid, title) {
        albumOid = oid || "";
        albumTitle = title || "";
        picked = 0;
        Roon.muse("albumImages", { oid: albumOid });
        open();
    }
    onClosed: Roon.muse("albumImagesClear")
    // The thumbnail of an image: the Core scales it (docs: albumImages.url, ?scale=<px>sq).
    function thumb(url) { return url ? url + (url.indexOf("?") >= 0 ? "&" : "?") + "scale=192sq" : ""; }
    // Screenshot hook: the confirm question.
    function shotConfirm() { coverConfirm.open(); }
    function shotYes() { coverConfirm.confirmed(); }

    StyledText {
        visible: !!root.g.loading && root.images.length === 0
        width: parent.width
        text: "Loading…"
        color: Theme.onSurfaceVariant
    }
    StyledText {
        visible: !root.g.loading && root.images.length === 0
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        text: "Roon has no images for this album."
        color: Theme.onSurfaceVariant
    }
    // The chosen image, as big as the dialog allows.
    Rectangle {
        visible: !!root.current
        width: parent.width
        height: Math.min(parent.width * 0.62, 320)
        radius: Theme.radius("m")
        color: Theme.surfaceContainerHighest
        clip: true
        Image {
            anchors.fill: parent
            anchors.margins: Ui.spacingS
            source: root.current ? root.current.url : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize.width: 1000
            sourceSize.height: 1000
        }
    }
    Column {
        visible: !!root.current
        width: parent.width
        StyledText {
            width: parent.width
            text: root.current ? (root.current.title || "Image") : ""
            font.weight: Ui.fontWeightMedium
        }
        StyledText {
            width: parent.width
            visible: text !== ""
            text: root.current ? [root.current.subtitle, root.current.width && root.current.height ? root.current.width + " × " + root.current.height : ""].filter(x => !!x).join(" · ") : ""
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
        }
    }
    Flow {
        visible: root.images.length > 1
        width: parent.width
        spacing: Ui.spacingS
        Repeater {
            model: root.images
            delegate: Rectangle {
                id: th
                required property var modelData
                required property int index
                width: 72
                height: 72
                radius: Theme.radius("s")
                color: Theme.surfaceContainerHighest
                border.width: index === root.picked ? 2 : 0
                border.color: Theme.primary
                clip: true
                activeFocusOnTab: true
                Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.picked = th.index; ev.accepted = true; } }
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title || "Image " + (index + 1)
                Image {
                    anchors.fill: parent
                    anchors.margins: 2
                    source: root.thumb(th.modelData.url)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize.width: 192
                    sourceSize.height: 192
                }
                StateLayer { hovered: tm.containsMouse; pressed: tm.pressed; focused: th.activeFocus }
                MouseArea { id: tm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.picked = th.index }
            }
        }
    }
    buttons: [
        DButton { variant: "text"; text: "Close"; onClicked: root.close() },
        DButton {
            variant: "filled"
            iconName: "image"
            text: "Set as album cover"
            visible: !!root.g.supportsSetMain
            enabled: !!root.current && !root.g.loading
            onClicked: coverConfirm.open()
        }
    ]
    ConfirmDialog {
        id: coverConfirm
        heading: "Set as album cover"
        message: "Are you sure you want to set this image as the album cover?"
        confirmText: "Yes"
        cancelText: "No"
        onConfirmed: { if (root.current) Roon.muse("albumSetMainImage", { oid: root.albumOid, image: String(root.current.id) }); }
    }
}
