import QtQuick
import Loom

// "Tags: A, B" on a detail page: a click opens the tag; right-click (or a touch long-press) opens Roon's popup_remove_tag,
// one entry "Remove tag", which takes this item off that tag (loadTagsFor {kind, oid} sets the item, tagItem {tag, on: false}).
LinkLine {
    id: root
    property var tags: []          // [{key|oid, name}]
    property string itemKind: "track"
    property string itemOid: ""
    signal openTag(string key)
    links: tags
    label: "Tags:"
    onActivated: key => openTag(key)
    property var menuTag: null
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.RightButton
        onPressed: m => root.openAt(m.x, m.y)
        onPressAndHold: m => root.openAt(m.x, m.y)
    }
    function openAt(x, y) {
        {
            const n = root.links.length;
            if (!n) return;
            // The chip under the pointer: links are laid out in order across the line.
            root.menuTag = root.links[Math.min(n - 1, Math.floor(x / Math.max(1, root.width) * n))];
            removeMenu.x = x; removeMenu.y = y;
            removeMenu.open();
        }
    }
    ActionMenu {
        id: removeMenu
        items: [{ text: "Remove tag", icon: "label_off", action: "remove" }]
        onTriggered: a => {
            if (!root.menuTag) return;
            Roon.muse("loadTagsFor", { kind: root.itemKind, oid: root.itemOid });
            Roon.muse("tagItem", { tag: String(root.menuTag.oid || root.menuTag.key || ""), on: false });
        }
    }
}
