import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_album_gallery`: a black dialog over the window with the close circle, the centred title ("1 of 1 image" or
// "x of y images"), the "Image info" link (`popup_image_info`: the file facts and "Set as album cover" after Roon's
// "Are you sure?"), a paged grid with previous / next arrows, a thumbnail strip with skip buttons, a tap on an image opens
// the fullscreen dialog, and the album's PDFs ("1 PDF" / "N PDFs") open the document picker. Left / Right page the grid.
// Loads albumImages {oid} on open and clears it (albumImagesClear) on close.
Controls.Popup {
    id: root
    property string oid: ""
    property var documents: []
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property var gallery: Roon.albumImages
    readonly property var images: gallery && String(gallery.oid) === oid && gallery.images ? gallery.images : []
    readonly property bool loading: !gallery || String(gallery.oid) !== oid || !!gallery.loading
    readonly property bool canSet: !!(gallery && gallery.supportsSetMain)
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property int perPage: narrow ? 4 : 6
    readonly property int pageCount: Math.max(1, Math.ceil(images.length / perPage))
    property int page: 0
    property int current: 0
    readonly property var shownImage: images.length > 0 ? images[Math.min(current, images.length - 1)] : null
    signal openDocuments
    signal openFullscreen(string url)

    function thumb(u) { return !u ? "" : /^(file|qrc):/.test(String(u)) ? String(u) : u + "?scale=320sq"; }
    function showOne(i) { current = i; page = Math.floor(i / perPage); }
    // Screenshot hooks.
    function shotInfo() { infoPopup.open(); }
    function shotConfirm() { confirm.open(); }

    parent: overlay
    x: 0
    y: 0
    width: overlay ? overlay.width : 0
    height: overlay ? overlay.height : 0
    modal: true
    dim: false
    padding: 0
    closePolicy: Controls.Popup.CloseOnEscape
    // Roon draws the gallery on black: light controls and text.
    palette.windowText: "white"
    palette.buttonText: "white"
    palette.text: "white"

    onAboutToShow: { page = 0; current = 0; if (oid !== "") Roon.muse("albumImages", { oid: oid }); }
    onClosed: Roon.muse("albumImagesClear")
    onPerPageChanged: page = Math.floor(current / perPage)

    background: Rectangle { color: "black" }   // Roon's black dialogs (#85%atom-black)
    Shortcut { sequence: "Left"; enabled: root.opened && !infoPopup.visible; onActivated: root.page = Math.max(0, root.page - 1) }
    Shortcut { sequence: "Right"; enabled: root.opened && !infoPopup.visible; onActivated: root.page = Math.min(root.pageCount - 1, root.page + 1) }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Controls.RoundButton {
                icon.color: Kirigami.Theme.textColor
                icon.name: "window-close"
                text: "Close"
                display: Controls.AbstractButton.IconOnly
                onClicked: root.close()
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.images.length === 1 ? "1 of 1 image" : (root.current + 1) + " of " + root.images.length + " images"
                font.weight: Font.DemiBold
                color: "white"
                visible: root.images.length > 0
            }
            Item { Layout.fillWidth: true; visible: root.images.length === 0 }
            Controls.Label {
                text: "Image info"
                color: "white"
                font.underline: infoHover.hovered
                visible: !!root.shownImage
                HoverHandler { id: infoHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: infoPopup.open() }
                Accessible.role: Accessible.Link
            }
        }

        // `tooLarge` (albumdetails.broo:1577): the front cover (or the only image) is over the cover size limit.
        Controls.Label {
            Layout.alignment: Qt.AlignHCenter
            visible: !!root.shownImage && !!root.shownImage.tooLarge
            text: "This image is too large to use as a cover"
            color: "white"
        }
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.loading; running: visible && root.opened }   // stops before the popup leaves the window, see SheetDialog
        Controls.Label {
            Layout.alignment: Qt.AlignHCenter
            visible: !root.loading && root.images.length === 0
            text: "This album has no other images."
            color: "white"
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.images.length > 0
            spacing: Kirigami.Units.smallSpacing
            Controls.RoundButton {
                icon.color: Kirigami.Theme.textColor
                icon.name: "go-previous"
                text: "Previous page"
                display: Controls.AbstractButton.IconOnly
                enabled: root.page > 0
                onClicked: root.page--
            }
            GridLayout {
                id: grid
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: root.narrow ? 2 : 3
                rowSpacing: Kirigami.Units.largeSpacing
                columnSpacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: root.images.slice(root.page * root.perPage, (root.page + 1) * root.perPage)
                    delegate: Item {
                        id: cell
                        required property var modelData
                        required property int index
                        readonly property int absolute: root.page * root.perPage + index
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 1
                        Image {
                            anchors.fill: parent
                            anchors.margins: Kirigami.Units.smallSpacing
                            source: root.thumb(cell.modelData.url)
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            sourceSize.width: 640
                            sourceSize.height: 640
                        }
                        Rectangle {
                            anchors.fill: parent
                            color: "transparent"
                            border.width: cell.absolute === root.current ? 2 : 0
                            border.color: Kirigami.Theme.highlightColor
                            radius: Kirigami.Units.cornerRadius
                        }
                        TapHandler { onTapped: { root.current = cell.absolute; root.openFullscreen(cell.modelData.url); } }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }
            Controls.RoundButton {
                icon.color: Kirigami.Theme.textColor
                icon.name: "go-next"
                text: "Next page"
                display: Controls.AbstractButton.IconOnly
                enabled: root.page < root.pageCount - 1
                onClicked: root.page++
            }
        }

        // The thumbnail strip: skip buttons move five images at a time.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: root.images.length > 1
            Controls.ToolButton {
                icon.name: "media-skip-backward"
            icon.color: "white"
                text: "Previous images"
                display: Controls.AbstractButton.IconOnly
                onClicked: strip.positionViewAtIndex(Math.max(0, strip.indexAt(strip.contentX + 1, 1) - 5), ListView.Beginning)
            }
            ListView {
                id: strip
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                orientation: ListView.Horizontal
                spacing: Kirigami.Units.smallSpacing
                clip: true
                model: root.images
                delegate: Item {
                    id: tn
                    required property var modelData
                    required property int index
                    width: Kirigami.Units.gridUnit * 4
                    height: width
                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        source: root.thumb(tn.modelData.url)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        sourceSize.width: 160
                        sourceSize.height: 160
                    }
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        border.width: tn.index === root.current ? 2 : 0
                        border.color: Kirigami.Theme.highlightColor
                    }
                    TapHandler { onTapped: root.showOne(tn.index) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
            Controls.ToolButton {
                icon.name: "media-skip-forward"
            icon.color: "white"
                text: "Next images"
                display: Controls.AbstractButton.IconOnly
                onClicked: strip.positionViewAtIndex(Math.min(root.images.length - 1, strip.indexAt(strip.contentX + 1, 1) + 5), ListView.Beginning)
            }
        }

        Controls.Label {
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: root.documents.length > 0
            text: root.documents.length === 1 ? "1 PDF" : root.documents.length + " PDFs"
            color: "white"
            font.underline: pdfHover.hovered
            HoverHandler { id: pdfHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.openDocuments() }
            Accessible.role: Accessible.Link
        }
    }

    // popup_image_info: the file's path, the format and size line, "Set as album cover".
    SheetPopup {
        id: infoPopup
        parent: Controls.Overlay.overlay
        anchors.centerIn: root.narrow ? undefined : Controls.Overlay.overlay
        padding: Kirigami.Units.largeSpacing
        palette.windowText: Kirigami.Theme.textColor
        palette.buttonText: Kirigami.Theme.textColor
        palette.text: Kirigami.Theme.textColor
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            implicitWidth: Kirigami.Units.gridUnit * 20
            Kirigami.SelectableLabel {
                Layout.fillWidth: true
                text: root.shownImage ? (root.shownImage.relativePath || root.shownImage.subtitle || root.shownImage.title || "") : ""
                wrapMode: TextEdit.WrapAnywhere
                color: Kirigami.Theme.textColor
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                color: Kirigami.Theme.disabledTextColor
                text: {
                    const i = root.shownImage;
                    if (!i)
                        return "";
                    const dims = i.width && i.height ? i.width + " x " + i.height : "";
                    return [i.format || "", dims, i.bpp ? i.bpp + "bpp" : "", i.tooLarge ? "This image is too large to use as a cover" : ""].filter(s => s !== "").join(", ");
                }
            }
            Controls.Button {
                Layout.alignment: Qt.AlignRight
                visible: root.canSet
                text: "Set as album cover"
                onClicked: { infoPopup.close(); confirm.open(); }
            }
        }
    }
    Kirigami.PromptDialog {
        id: confirm
        parent: Controls.Overlay.overlay
        title: "Are you sure?"
        subtitle: "Are you sure you want to set this image as the album cover?"
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: if (root.shownImage) Roon.muse("albumSetMainImage", { oid: root.oid, image: String(root.shownImage.id) })
    }
}
