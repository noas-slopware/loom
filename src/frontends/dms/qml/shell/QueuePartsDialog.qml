import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's queue parts view (win_queue_parts), from a queue row's "View parts...": the work's title, its image, the composers and
// performers, then one row per part with its performers, its length and what it is right now (playing, Unavailable, Corrupt).
// Clicking a part opens Roon's row menu for it without Remove: "Play this now" (not the playing part) and "Play from here".
// The data is loomd's `queueParts` prop (docs: Item menus, Queue row). A dialog on a desktop width, a bottom sheet on a phone.
LoomPopup {
    id: root
    dialog: !Ui.compact
    placesItself: true
    readonly property var q: Roon.queueParts || ({})
    // The queue row this view was opened for; the prop still holds the last one until queuePartsClear lands.
    property string itemId: ""
    readonly property bool mine: String(q.id || "") === itemId
    readonly property var parts: mine ? (q.parts || []) : []
    signal openArtist(string key)

    function openFor(id) {
        itemId = String(id);
        Roon.muse("queueParts", { id: itemId });
        open();
    }
    onClosed: Roon.muse("queuePartsClear")
    // The item left the queue (loomd says gone): nothing to show.
    onQChanged: if (visible && mine && q.gone) close()

    parent: Overlay.overlay
    padding: 0
    width: sheet ? parent.width : Math.min(560, parent ? parent.width - Style.spacingXL * 2 : 560)
    readonly property real maxHeight: parent ? parent.height * (sheet ? 0.85 : 0.8) : 600
    height: Math.min(implicitHeight, maxHeight)
    x: sheet ? 0 : (parent ? Math.round((parent.width - width) / 2) : 0)
    y: sheet ? (parent ? parent.height - height : 0) : (parent ? Math.round((parent.height - height) / 2) : 0)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // Screenshot hook: the row menu of part `i`.
    function shotMenu(i) { const r = partRep.itemAt(i); if (r) r.clicked(); }
    // Screenshot hook: pick an entry of part `i`'s row menu (the mock log shows the call).
    function shotAction(i, a) { const r = partRep.itemAt(i); if (!r) return; root.menuPart = String(r.modelData.id); root.menuPlaying = !!r.modelData.playing; partMenu.triggered(a); }
    // The part a menu is open for.
    property string menuPart: ""
    property bool menuPlaying: false
    ActionMenu {
        id: partMenu
        items: {
            const l = [];
            if (!root.menuPlaying)
                l.push({ text: "Play this now", icon: "play_arrow", action: "playNow" });
            l.push({ text: "Play from here", icon: "playlist_play", action: "playFromHere" });
            return l;
        }
        onTriggered: a => Roon.itemAction("queuePart", root.menuPart, a, {})
    }

    contentItem: Column {
        spacing: 0
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }

        // Header: the image, the work and who made it.
        Item {
            width: parent.width
            height: head.implicitHeight + Style.spacingXL * 2
            Row {
                id: head
                x: Style.spacingXL
                y: Style.spacingXL
                width: parent.width - Style.spacingXL * 2
                spacing: Style.spacingL
                CoverArt {
                    id: cover
                    width: root.sheet ? 72 : 96
                    height: width
                    imageKey: root.mine ? (root.q.image || "") : ""
                    radius: Style.cornerRadiusM
                    requestSize: 192
                    placeholderIcon: "library_music"
                }
                Column {
                    width: parent.width - cover.width - Style.spacingL
                    anchors.verticalCenter: cover.verticalCenter
                    spacing: 2
                    LineText {
                        width: parent.width
                        text: root.mine && root.q.title ? root.q.title : "Parts"
                        font.pixelSize: Style.fontSizeXLarge
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                    }
                    LinkLine {
                        width: parent.width
                        visible: links.length > 0
                        label: "Composed by"
                        links: root.mine ? (root.q.composers || []) : []
                        fontSize: Style.fontSizeMedium
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        menuKind: "artist"
                        onActivated: key => { root.close(); root.openArtist(key); }
                    }
                    LinkLine {
                        width: parent.width
                        visible: links.length > 0
                        label: "Performed by"
                        links: root.mine ? (root.q.performers || []) : []
                        fontSize: Style.fontSizeMedium
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        menuKind: "artist"
                        onActivated: key => { root.close(); root.openArtist(key); }
                    }
                }
            }
        }

        // One row per part.
        DFlickable {
            id: flick
            width: parent.width
            height: Math.min(partCol.implicitHeight + Style.spacingS, root.maxHeight - head.implicitHeight - Style.spacingXL * 2 - buttons.height)
            contentHeight: partCol.implicitHeight
            clip: true
            interactive: contentHeight > height
            Column {
                id: partCol
                x: Style.spacingXL
                width: flick.width - Style.spacingXL * 2
                spacing: 2
                LoadingState { compact: true; visible: root.parts.length === 0 && root.mine && root.q.loading !== false; width: parent.width }
                EmptyState { compact: true; visible: root.parts.length === 0 && !(root.mine && root.q.loading !== false); width: parent.width; icon: "queue_music"; text: "Nothing to show." }
                Repeater {
                    id: partRep
                    model: root.parts
                    delegate: ListRow {
                        id: prow
                        required property var modelData
                        required property int index
                        readonly property bool dead: modelData.available === false || !!modelData.corrupt
                        width: partCol.width
                        height: Math.max(64, ptext.implicitHeight + Style.spacingM * 2)
                        first: index === 0
                        last: index === root.parts.length - 1
                        selected: !!modelData.playing
                        onClicked: {
                            root.menuPart = String(modelData.id);
                            root.menuPlaying = !!modelData.playing;
                            partMenu.parent = prow;
                            partMenu.x = Math.max(Style.spacingS, prow.width - Style.spacingL * 2 - partMenu.implicitWidth);
                            partMenu.y = prow.height - Style.spacingS;
                            partMenu.open();
                        }
                        Accessible.name: modelData.title || ""
                        Item {
                            id: lead
                            width: 32; height: 32
                            anchors.verticalCenter: parent.verticalCenter
                            NowPlayingBars { anchors.centerIn: parent; visible: !!prow.modelData.playing; color: Style.onSecondaryContainer }
                            LineText {
                                anchors.centerIn: parent
                                visible: !prow.modelData.playing
                                text: prow.index + 1
                                color: Style.onSurfaceVariant
                                font.features: { "tnum": 1 }
                            }
                        }
                        Column {
                            id: ptext
                            anchors.left: lead.right
                            anchors.leftMargin: Style.spacingM
                            anchors.right: plen.left
                            anchors.rightMargin: Style.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            LineText {
                                width: parent.width
                                text: prow.modelData.title || ""
                                font.pixelSize: Style.fontSizeLarge
                                opacity: prow.dead ? 0.6 : 1
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                            }
                            LineText {
                                width: parent.width
                                visible: text !== ""
                                readonly property var names: (prow.modelData.mainPerformers || []).map(p => p.name).filter(n => !!n)
                                text: names.length > 0 ? "Performed by " + names.join(", ") : ""
                                color: Style.onSurfaceVariant
                                font.pixelSize: Style.fontSizeSmall
                            }
                            LineText {
                                width: parent.width
                                visible: prow.dead
                                text: prow.modelData.available === false ? "Unavailable" : "Corrupt"
                                color: Style.error
                                font.pixelSize: Style.fontSizeSmall
                                font.weight: Style.fontWeightMedium
                            }
                        }
                        LineText {
                            id: plen
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: Ui.formatTime(prow.modelData.length || 0)
                            color: Style.onSurfaceVariant
                            font.features: { "tnum": 1 }
                        }
                    }
                }
            }
        }

        Item {
            id: buttons
            width: parent.width
            height: closeBtn.implicitHeight + Style.spacingL * 2
            LoomButton {
                id: closeBtn
                anchors.right: parent.right
                anchors.rightMargin: Style.spacingXL
                anchors.verticalCenter: parent.verticalCenter
                variant: "text"
                text: "Close"
                onClicked: root.close()
            }
        }
    }
}
