import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The album editor's images (Roon's album gallery): every image the Core holds for the album, with "Set as album cover"
// after Roon's confirm. Loads on show (albumImages {oid}), clears with the editor (albumImagesClear).
// Roon.albumImages = { oid, album, loading, supportsSetMain, images: [{ id, url, title, subtitle, width, height }] }.
ColumnLayout {
    id: root
    property string oid: ""
    readonly property var gallery: Roon.albumImages
    readonly property var images: root.gallery && String(root.gallery.oid) === root.oid && root.gallery.images ? root.gallery.images : []
    readonly property bool loading: !root.gallery || String(root.gallery.oid) !== root.oid || !!root.gallery.loading
    readonly property bool canSet: !!(root.gallery && root.gallery.supportsSetMain)
    property string chosen: ""

    function load() { if (root.oid !== "") Roon.muse("albumImages", { oid: root.oid }); }
    function clear() { Roon.muse("albumImagesClear"); }
    // Screenshot hook: the confirm for the first image of the gallery the Core sent.
    function shotConfirm() { if (root.images.length > 0) { root.chosen = String(root.images[0].id); confirm.open(); } }
    onOidChanged: load()
    Component.onCompleted: load()

    spacing: Kirigami.Units.smallSpacing

    Controls.Label { text: "Images"; font.weight: Font.DemiBold }
    Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.loading; running: visible }
    Controls.Label {
        Layout.fillWidth: true
        visible: !root.loading && root.images.length === 0
        text: "This album has no other images."
        color: Kirigami.Theme.disabledTextColor
    }
    Flow {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: root.images
            delegate: ColumnLayout {
                id: img
                required property var modelData
                width: Kirigami.Units.gridUnit * 11
                spacing: Kirigami.Units.smallSpacing
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: width
                    radius: Kirigami.Units.cornerRadius
                    color: Qt.alpha(Kirigami.Theme.textColor, 0.08)
                    clip: true
                    Image {
                        anchors.fill: parent
                        source: img.modelData.url ? img.modelData.url + "?scale=320sq" : ""
                        asynchronous: true
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: 320
                        sourceSize.height: 320
                    }
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Kirigami.Units.iconSizes.large
                        height: width
                        visible: !img.modelData.url
                        source: "image-x-generic"
                        opacity: 0.5
                    }
                }
                Controls.Label { Layout.fillWidth: true; text: img.modelData.title || ""; elide: Text.ElideMiddle }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: [img.modelData.subtitle, img.modelData.width && img.modelData.height ? img.modelData.width + " × " + img.modelData.height : ""].filter(s => !!s).join(" · ")
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Button {
                    Layout.fillWidth: true
                    visible: root.canSet
                    text: "Set as album cover"
                    onClicked: { root.chosen = String(img.modelData.id); confirm.open(); }
                }
            }
        }
    }

    Kirigami.PromptDialog {
        id: confirm
        title: "Set as album cover"
        subtitle: "Are you sure you want to set this image as the album cover?"
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: Roon.muse("albumSetMainImage", { oid: root.oid, image: root.chosen })
    }
}
