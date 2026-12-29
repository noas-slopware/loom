import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's selection bar (docs/ipc-protocol.md "Selection bar"). It draws what loomd's `selectionBar` prop says and nothing
// more: the count ("N selected", with the ▾ Select all / Select none on browsers), the play button (a split button over
// the play menu), ⋯ (the item menu of the selection), then the surface's own buttons (Edit on History, Merge, Remove,
// Delete) and the close button. The page owns the selection (`sel`, widgets/SelectionState.qml); this asks loomd
// whenever it changes (`selectionBar {surface, kind, oids | page + all + except, hint}`) and sends `selectionBarClear`
// when it ends. A floating pill at the bottom of the page; put it last in the page's Item so it sits over the list.
Rectangle {
    id: root
    objectName: "selectionBar"
    property var sel: null
    readonly property bool compact: Ui.compact
    // Only the answer for this surface counts (the prop is shared, and it arrives after the selection changed).
    readonly property var bar: sel && Roon.selectionBar && Roon.selectionBar.surface === sel.surface ? Roon.selectionBar : ({})
    readonly property bool answered: !!bar.surface
    // Roon's play buttons: loomd sends the user's saved list for the kind (Settings > Play actions), in its order.
    readonly property var plays: bar.play || []
    // The kind's Play actions list was saved empty (not a selection that can't play).
    readonly property bool noActions: {
        const cat = ({ album: "albums", track: "tracks_and_performances", playlist: "playlists", tag: "tags", work: "compositions", artist: "composers_artists", composer: "composers_artists" })[bar.kind || ""];
        const c = (Roon.playActions.categories || []).find(x => x.id === cat);
        return !!c && (c.items || []).length === 0;
    }
    // Roon registers Escape to the same clear as ✕ (selectionbars.broo:111), on every page with a bar.
    Shortcut { sequence: "Escape"; enabled: root.visible && !!root.sel && root.sel.active; onActivated: root.sel.close() }
    readonly property string countText: answered && bar.countText ? bar.countText : (sel && sel.all ? "All selected" : (sel ? sel.localCount : 0) + " selected")
    readonly property bool hasSelectMenu: answered && !!bar.selectAll && !!bar.selectMenu
    readonly property var del: bar.delete || null
    // History's Edit opens Roon's history editor, which belongs to the page.
    signal editRequested
    signal closed
    // The shell's "Back to top" button gives the bottom edge to a selection bar that is up (Ui.selectionBars counts them).
    property bool counted: false
    function syncCounted() { if (visible !== counted) { Ui.selectionBars += visible ? 1 : -1; counted = visible; } }
    onVisibleChanged: syncCounted()
    Component.onCompleted: syncCounted()
    Component.onDestruction: { if (counted) Ui.selectionBars -= 1; clearBar(); }

    // ---- what loomd is told ------------------------------------------------------------------------------------------
    property bool sent: false
    function sync() {
        if (!sel || !sel.active) { clearBar(); return; }
        sent = true;
        Roon.muse("selectionBar", sel.barArgs(Ui.compact));
    }
    function clearBar() { if (sent) { sent = false; Roon.muse("selectionBarClear", {}); } }
    Timer { id: push; interval: 30; onTriggered: root.sync() }
    Connections {
        target: root.sel
        function onRevisionChanged() { push.restart(); }
        function onActiveChanged() { push.restart(); }
    }
    onCompactChanged: push.restart()
    // Screenshot hooks: press every button once with the selection kept (the mock log shows each call).
    property bool keep: false
    function done() { if (!keep && sel) sel.close(); }

    // ---- the buttons' calls ------------------------------------------------------------------------------------------
    function play(how) {
        Roon.muse("playSelection", sel.callArgs({ how: how }));
        done();
    }
    function more() {
        Ui.selectionMenu(sel.callKind, sel.args(), moreButton, { context: sel.context });
    }
    function merge() {
        mergePending = true;
        Ui.mergeRequested(bar.merge.kind, sel.args());
    }
    property bool mergePending: false
    Connections {
        target: Ui
        function onMergeFinished(ok) { if (root.mergePending) { root.mergePending = false; if (ok) root.done(); } }
    }
    function remove() { Roon.muse("playlistRemoveItems", { items: sel.keys }); done(); }
    function doDelete() { if (del && del.call) Roon.muse(del.call.method, del.call.args || {}); done(); }
    function shotFire() {
        keep = true;
        for (const p of plays) play(p.how);
        if (bar.more) more();
        if (bar.edit) editRequested();
        if (bar.merge) merge();
        if (bar.remove) remove();
        if (del) doDelete();
        keep = false;
    }
    function shotSelectMenu() { selectMenu.open(); }
    function shotPlayMenu() { playButton.openMenu(); }
    function shotConfirm(what) { if (what === "remove") removeDlg.get().open(); else if (what === "delete") deleteDlg.get().open(); }

    // ---- look --------------------------------------------------------------------------------------------------------
    height: 56
    width: Math.min(parent ? parent.width - (compact ? Style.spacingM : Style.spacingXL) * 2 : 600, content.implicitWidth + (compact ? Style.spacingS : Style.spacingL) * 2)
    radius: height / 2
    color: Style.secondaryContainer
    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: Ui.pageEndInset > 0 ? Ui.pageEndInset - Style.spacingS : compact ? Style.spacingL : Style.spacingXL
    z: 20
    Rectangle { anchors.fill: parent; radius: parent.radius; color: "transparent"; border.width: 1; border.color: Style.withAlpha(Style.outlineVariant, 0.5) }

    function playIcon(how) {
        switch (how) {
        case "next": return "playlist_play";
        case "queue": return "queue_music";
        case "shuffle": return "shuffle";
        case "radio": return "radio";
        default: return "play_arrow";
        }
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: Style.spacingXS
        // The count; on browsers it opens Select all / Select none.
        Rectangle {
            id: countButton
            anchors.verticalCenter: parent.verticalCenter
            height: Style.buttonHeightS
            width: countRow.implicitWidth + Style.spacingM * 2
            radius: height / 2
            color: "transparent"
            activeFocusOnTab: root.hasSelectMenu
            Keys.onPressed: ev => { if (root.hasSelectMenu && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { selectMenu.open(); ev.accepted = true; } }
            Accessible.role: root.hasSelectMenu ? Accessible.Button : Accessible.StaticText
            Accessible.name: root.countText
            Row {
                id: countRow
                anchors.centerIn: parent
                spacing: Style.spacingXS
                LineText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.countText
                    font.weight: Style.fontWeightMedium
                    color: Style.onSecondaryContainer
                }
                DIcon { visible: root.hasSelectMenu; anchors.verticalCenter: parent.verticalCenter; name: "arrow_drop_down"; size: Style.iconSize; color: Style.onSecondaryContainer }
            }
            StateLayer {
                id: countMouse
                stateColor: Style.onSecondaryContainer
                focused: countButton.activeFocus
                disabled: !root.hasSelectMenu
                anchors.fill: parent
                enabled: root.hasSelectMenu
                onClicked: selectMenu.open()
            }
            ActionMenu {
                id: selectMenu
                y: -height - Style.spacingXS
                items: (root.bar.selectMenu || []).map(m => ({ text: m.label, icon: m.id === "selectAll" ? "select_all" : "deselect", action: m.id }))
                onTriggered: a => { if (a === "selectAll") root.sel.selectAll(); else root.sel.selectNone(); }
            }
        }
        // Play: Roon's split button over the play menu (a plain button when only one play action is left).
        LoomSplitButton {
            id: playButton
            visible: root.plays.length > 0
            anchors.verticalCenter: parent.verticalCenter
            text: root.plays.length ? root.plays[0].label : ""
            iconName: root.plays.length ? root.playIcon(root.plays[0].how) : "play_arrow"
            showLabel: !root.compact
            hasMenu: root.plays.length > 1
            menuAbove: true
            menuItems: root.plays.map(p => ({ text: p.label, icon: root.playIcon(p.how), action: p.how }))
            onClicked: root.play(root.plays[0].how)
            onMenuTriggered: a => root.play(a)
        }
        // Roon's line when Settings > Play actions left nothing for this kind (the bar's `play` is empty but the kind plays).
        LineText {
            visible: root.answered && root.plays.length === 0 && root.noActions
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(260, implicitWidth)
            text: "No Play actions available - Please visit Settings to customize Play actions"
            font.pixelSize: Style.fontSizeSmall
            color: Style.onSecondaryContainer
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        LoomIconButton {
            id: moreButton
            visible: root.answered && !!root.bar.more
            anchors.verticalCenter: parent.verticalCenter
            iconName: "more_horiz"; tooltipText: "More"
            iconColor: Style.onSecondaryContainer
            onClicked: root.more()
        }
        LoomButton {
            Accessible.name: root.bar.edit ? root.bar.edit.label : ""
            visible: !!root.bar.edit
            anchors.verticalCenter: parent.verticalCenter
            variant: "text"; buttonHeight: Style.buttonHeightS
            iconName: "edit"; text: !root.compact ? (root.bar.edit ? root.bar.edit.label : "") : ""
            tooltipText: root.bar.edit ? root.bar.edit.label : ""
            onClicked: root.editRequested()
        }
        LoomButton {
            visible: !!root.bar.merge
            anchors.verticalCenter: parent.verticalCenter
            variant: "text"; buttonHeight: Style.buttonHeightS
            iconName: "merge"; text: root.bar.merge ? root.bar.merge.label : ""
            onClicked: root.merge()
        }
        LoomButton {
            visible: !!root.bar.remove
            anchors.verticalCenter: parent.verticalCenter
            variant: "text"; buttonHeight: Style.buttonHeightS
            iconName: "playlist_remove"; text: root.bar.remove ? root.bar.remove.label : ""
            onClicked: removeDlg.get().open()
        }
        LoomButton {
            visible: !!root.del
            anchors.verticalCenter: parent.verticalCenter
            variant: "text"; buttonHeight: Style.buttonHeightS
            iconName: "delete"; text: root.del ? root.del.label : ""
            enabled: !!root.del && root.del.enabled !== false
            onClicked: deleteDlg.get().open()
        }
        LoomIconButton {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "close"; tooltipText: "Close"
            iconColor: Style.onSecondaryContainer
            onClicked: { if (root.sel) root.sel.close(); root.closed(); }
        }
    }

    // Roon's confirms (remove_click, confirm_and_delete_playlists / _tags): its title and text, its buttons.
    Lazy {
        id: removeDlg
        ConfirmDialog {
            heading: root.bar.remove ? root.bar.remove.confirmTitle : ""
            message: root.bar.remove ? root.bar.remove.confirmText : ""
            confirmText: root.bar.remove && root.bar.remove.buttons === "DELETECANCEL" ? "Delete" : "Yes"
            cancelText: root.bar.remove && root.bar.remove.buttons === "DELETECANCEL" ? "Cancel" : "No"
            onConfirmed: root.remove()
        }
    }
    Lazy {
        id: deleteDlg
        ConfirmDialog {
            heading: root.del ? root.del.confirmTitle : ""
            message: root.del ? root.del.confirmText : ""
            confirmText: root.del && root.del.buttons === "DELETECANCEL" ? "Delete" : "Yes"
            cancelText: root.del && root.del.buttons === "DELETECANCEL" ? "Cancel" : "No"
            onConfirmed: root.doDelete()
        }
    }
}
