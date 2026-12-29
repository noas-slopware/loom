import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// An album's images (Roon's image gallery, popup_image_info): every image the Core has for the album, one big, the rest as
// thumbnails. "Set as album cover" asks Roon's own question first, then albumSetMainImage; the gallery reloads and the album
// updates itself. The data is loomd's `albumImages` prop (docs: Item menus, New calls).
LoomDialog {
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
    // Roon's gallery pages its thumbnails (previous / next page) and counts "x of y images".
    property int page: 0
    readonly property int perPage: 12
    readonly property int pages: Math.max(1, Math.ceil(images.length / perPage))
    function thumb(url) { return url ? url + (url.indexOf("?") >= 0 ? "&" : "?") + "scale=192sq" : ""; }
    // Screenshot hook: the confirm question.
    function shotConfirm() { coverConfirm.get().open(); }
    function shotYes() { coverConfirm.get().confirmed(); }

    LoadingState { compact: true; visible: !!root.g.loading && root.images.length === 0; width: parent.width }
    EmptyState { compact: true; visible: !root.g.loading && root.images.length === 0; width: parent.width; icon: "image"; text: "Loom has no images for this album." }
    // The chosen image, as big as the dialog allows.
    Rectangle {
        visible: !!root.current
        width: parent.width
        height: Math.min(parent.width * 0.62, 320)
        radius: Style.cornerRadiusM
        color: Style.chipSurfaceNested
        clip: true
        Image {
            anchors.fill: parent
            anchors.margins: Style.spacingS
            source: root.current ? root.current.url : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize.width: 1000
            sourceSize.height: 1000
        }
        // A tap shows the image full screen (dialog_album_fullscreen).
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: fullView.get().open() }
    }
    Row {
        visible: !!root.current
        spacing: Style.spacingL
        LineText { text: root.images.length === 1 ? "1 of 1 image" : (root.picked + 1) + " of " + root.images.length + " images"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
        LinkText { text: "Image info"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter; onActivated: imageInfo.get().open() }
    }
    // albumdetails.broo:1577: the front cover (or the only image) over 16 MB.
    LineText { visible: !!root.current && root.current.tooLarge === true; width: parent.width; text: "This image is too large to use as a cover"; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Column {
        visible: !!root.current
        width: parent.width
        LineText {
            width: parent.width
            text: root.current ? (root.current.title || "Image") : ""
            font.weight: Style.fontWeightMedium
        }
        LineText {
            width: parent.width
            visible: text !== ""
            text: root.current ? [root.current.subtitle, root.current.width && root.current.height ? root.current.width + " × " + root.current.height : ""].filter(x => !!x).join(" · ") : ""
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
        }
    }
    Row {
        visible: root.pages > 1
        spacing: Style.spacingS
        LoomIconButton { iconName: "chevron_left"; tooltipText: "Previous page"; enabled: root.page > 0; onClicked: root.page-- }
        LineText { text: (root.page + 1) + " / " + root.pages; anchors.verticalCenter: parent.verticalCenter; color: Style.onSurfaceVariant }
        LoomIconButton { iconName: "chevron_right"; tooltipText: "Next page"; enabled: root.page < root.pages - 1; onClicked: root.page++ }
    }
    Flow {
        visible: root.images.length > 1
        width: parent.width
        spacing: Style.spacingS
        Repeater {
            model: root.images.slice(root.page * root.perPage, (root.page + 1) * root.perPage)
            delegate: Rectangle {
                id: th
                required property var modelData
                required property int index
                readonly property int abs: root.page * root.perPage + index
                width: 72
                height: 72
                radius: Style.cornerRadiusS
                color: Style.chipSurfaceNested
                border.width: abs === root.picked ? 2 : 0
                border.color: Style.primary
                clip: true
                activeFocusOnTab: true
                Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.picked = th.abs; ev.accepted = true; } }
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
                StateLayer { id: tm; focused: th.activeFocus; anchors.fill: parent; onClicked: root.picked = th.abs }
            }
        }
    }
    buttons: [
        LoomButton { variant: "text"; text: "Close"; onClicked: root.close() },
        LoomButton {
            variant: "filled"
            iconName: "image"
            text: "Set as album cover"
            visible: !!root.g.supportsSetMain
            enabled: !!root.current && !root.g.loading
            onClicked: coverConfirm.get().open()
        }
    ]
    function sizeText(b) { if (!(b >= 0)) return ""; if (b < 1000) return b + " bytes"; if (b < 1000000) return Math.ceil(b / 1000) + " KB"; if (b < 1000000000) return (Math.floor(b / 100000) / 10) + " MB"; return (Math.floor(b / 100000000) / 10) + " GB"; }
    // popup_image_info: the file's path, its format and size, and "Set as album cover".
    Lazy {
        id: imageInfo
        LoomDialog {
            id: imageInfo
            heading: "Image info"
            dialogWidth: 400
            LineText { width: parent.width; text: root.current ? root.current.subtitle || root.current.title || "" : ""; wrapMode: Text.WrapAnywhere }
            LineText { text: root.current && root.current.width ? [root.current.format || "", root.current.width + " x " + root.current.height, root.current.bpp ? root.current.bpp + "bpp" : "", root.current.fileSize >= 0 ? root.sizeText(root.current.fileSize) : ""].filter(x => !!x).join(" · ") : ""; color: Style.onSurfaceVariant }
            LineText { visible: !!root.current && root.current.tooLarge === true; width: parent.width; text: "This image is too large to use as a cover"; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Close"; onClicked: imageInfo.close() },
                LoomButton { visible: !!root.g.supportsSetMain; enabled: !(root.current && root.current.tooLarge === true); variant: "tonal"; text: "Set as album cover"; onClicked: { imageInfo.close(); coverConfirm.get().open(); } }
            ]
        }
    }
    // dialog_album_fullscreen: the image on black, scaled to fit.
    Lazy {
        id: fullView
        Popup {
            id: fullView
            parent: Overlay.overlay
            x: 0; y: 0
            width: Overlay.overlay ? Overlay.overlay.width : 800
            height: Overlay.overlay ? Overlay.overlay.height : 600
            modal: true
            padding: 0
            background: Rectangle { color: "black" }
            Image { anchors.fill: parent; anchors.margins: Style.spacingXL; source: root.current ? root.current.url : ""; fillMode: Image.PreserveAspectFit; asynchronous: true }
            DLoadingIndicator { visible: running; anchors.centerIn: parent; running: fullView.visible && !!root.current && parent.children[0].status === Image.Loading }
            LoomIconButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingL; iconName: "close"; iconColor: "white"; tooltipText: "Close"; onClicked: fullView.close() }
        }
    }
    Lazy {
        id: coverConfirm
        ConfirmDialog {
            heading: "Are you sure?"
            message: "Are you sure you want to set this image as the album cover?"
            confirmText: "Yes"
            cancelText: "No"
            onConfirmed: { if (root.current) Roon.muse("albumSetMainImage", { oid: root.albumOid, image: String(root.current.id) }); }
        }
    }
}
