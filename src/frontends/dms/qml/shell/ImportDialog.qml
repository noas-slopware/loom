import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's drag and drop import (win_dragdrop and importlocation_picker, import.broo:53-290): files or
// folders dropped on the window are copied to an import location on the Core ("Yes, copy!" ->
// importFiles {paths, location}). A drop of image files only, or of web links, is not an import.
// With no import location: Roon's "Import error". The location picked is remembered (Roon's
// lastimportlocation) and made the Core's import location (importLocationSet).
LoomDialog {
    id: root
    signal addFolder
    property var paths: []
    property string mode: "addingfiles"   // addingfiles | addingfolder | addingfolders
    readonly property var il: Roon.importLocations || ({})
    readonly property var locations: il.items || []
    readonly property bool none: locations.length === 0
    property string picked: ""
    Settings { id: store; category: "import"; property string lastLocation: "" }
    readonly property var current: locations.find(l => String(l.oid) === picked) || null

    // Roon's drop rules (ev_drag_drop_newfiles_cb): http(s) links and image-only drops are ignored.
    function begin(urls) {
        const list = [];
        for (const u of urls) {
            const s = String(u);
            if (s.startsWith("http://") || s.startsWith("https://")) continue;
            list.push(decodeURIComponent(s.replace(/^file:\/\//, "")));
        }
        if (list.length === 0) return;
        if (list.every(p => /\.(tif|tiff|bmp|gif|jpg|jpeg|png)$/i.test(p))) return;
        const dirs = list.filter(p => !/\.[A-Za-z0-9]{1,5}$/.test(p));
        mode = dirs.length === 0 ? "addingfiles" : dirs.length === 1 && list.length === 1 ? "addingfolder" : "addingfolders";
        paths = list;
        const keep = locations.find(l => String(l.oid) === store.lastLocation && l.online)
                  || locations.find(l => l.current && l.online) || locations.find(l => l.online) || null;
        picked = keep ? String(keep.oid) : "";
        open();
    }
    function pick(l) {
        picked = String(l.oid);
        store.lastLocation = picked;
        if (!l.current) Roon.muse("importLocationSet", { oid: String(l.oid) });
    }

    heading: none ? "Import error" : "Do you want to copy these files to your Loom library?"
    dialogWidth: 520

    LineText {
        visible: root.none
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.onSurfaceVariant
        text: (root.il.empty || {}).text || "No import locations are available. Please add or enable one before importing."
    }
    Text {
        visible: !root.none
        width: parent.width
        wrapMode: Text.WordWrap
        textFormat: Text.RichText
        font.family: Style.fontFamily
        font.pixelSize: Style.fontSizeMedium
        color: Style.onSurfaceVariant
        text: "If you would prefer to leave them where they are, you can <a href=\"add\" style=\"color:" + Style.primary + "; text-decoration:none;\">Add A Folder</a>."
        onLinkActivated: { root.close(); root.addFolder(); }
        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }
    LineText {
        visible: !root.none
        width: parent.width
        text: root.paths.length === 1 ? root.paths[0] : root.paths.length + " items"
        font.pixelSize: Style.fontSizeSmall
        color: Style.onSurfaceVariant
    }
    LineText { visible: !root.none; text: "Copy these files to:"; font.weight: Style.fontWeightMedium }
    LineText {
        visible: !root.none && !!root.il.notice && !(root.current && root.current.online)
        width: parent.width
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.error
        text: root.il.notice || ""
    }
    Column {
        visible: !root.none
        width: parent.width
        spacing: 2
        Repeater {
            model: root.locations
            delegate: ListRow {
                id: loc
                required property var modelData
                required property int index
                width: parent.width
                height: 64
                first: index === 0
                last: index === root.locations.length - 1
                selected: String(modelData.oid) === root.picked
                interactive: !!modelData.online
                onClicked: root.pick(modelData)
                DIcon { id: locIcon; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: loc.selected ? "radio_button_checked" : "radio_button_unchecked"; color: loc.selected ? Style.primary : Style.onSurfaceVariant }
                Column {
                    anchors.left: locIcon.right; anchors.leftMargin: Style.spacingM
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    LineText { width: parent.width; text: loc.modelData.name || ""; font.weight: Style.fontWeightMedium; opacity: loc.modelData.online ? 1 : 0.5 }
                    LineText {
                        width: parent.width
                        text: loc.modelData.online ? (loc.modelData.freeText || "") : (loc.modelData.offlineReason || "")
                        color: loc.modelData.online ? Style.onSurfaceVariant : Style.error
                        font.pixelSize: Style.fontSizeSmall
                    }
                }
            }
        }
    }

    buttons: [
        LoomButton { variant: "text"; text: root.none ? "Add location" : "Cancel"; onClicked: { root.close(); if (root.none) root.addFolder(); } },
        LoomButton {
            variant: root.none ? "text" : "filled"
            text: root.none ? "Cancel" : "Yes, copy!"
            enabled: root.none || (!!root.current && !!root.current.online)
            onClicked: {
                if (!root.none)
                    Roon.muse("importFiles", { paths: root.paths, location: root.picked });
                root.close();
            }
        }
    ]
}
