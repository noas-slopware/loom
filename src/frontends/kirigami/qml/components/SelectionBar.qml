import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's selection bar, drawn from what loomd says (docs "Selection bar"): the count ("N selected", with a drop-down
// of Select all / Select none on the browsers), Play (a split button: the play menu is `selectionBar.play`), ⋯ (the item
// menu of the whole selection), then only what this surface has (Edit on History, Merge, Remove, Delete), and ✕.
// The page owns the SelectionState and the rows; this sends `selectionBar` whenever the selection changes, sends
// `selectionBarClear` when it ends, and maps each button to its call. Select all on a paged browser goes out as
// {page, all: true, except}, never as oids.
//   surface      Roon's surface name: albums, tracks, album, artists, composers, works, history, playlists, playlist, tags
//   kind         the rows' kind for `selectionBar` (playlistItem on a playlist's page)
//   playKind     the kind Play and ⋯ use ("" = kind; a playlist's or the history's rows are tracks underneath)
//   menuContext  `hint.context` of the ⋯ menu
//   dropdown     the count has Select all / Select none (the browsers; not the album's track list)
RowLayout {
    id: root
    property var sel: null
    property string surface: ""
    property string kind: ""
    property string playKind: ""
    property string menuContext: "grid"
    property bool dropdown: true
    readonly property string pk: playKind !== "" ? playKind : kind
    readonly property bool phone: !!Router.window && (Router.window.compact || Kirigami.Settings.isMobile)
    readonly property var bar: Roon.selectionBar || ({})
    readonly property bool fresh: !!sel && sel.has && bar.surface === surface && Number(bar.count) > 0
    readonly property var playItems: fresh ? (bar.play || []) : []
    readonly property var mainPlay: {
        for (let i = 0; i < playItems.length; i++)
            if (playItems[i]["default"])
                return playItems[i];
        return playItems.length > 0 ? playItems[0] : null;
    }
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 30
    readonly property real touch: Kirigami.Settings.isMobile || Kirigami.Settings.tabletMode ? Kirigami.Units.gridUnit * 2.75 : 0
    readonly property var icons: ({ now: "media-playback-start", shuffle: "media-playlist-shuffle", next: "media-skip-forward",
                                    queue: "list-add", radio: "radio" })
    property bool mergeAsked: false
    // Test hook: press one of the bar's buttons by name (play:<how>, all, none, more, edit, merge, mergePick, removeYes, deleteYes).
    function press(what) {
        if (what.startsWith("play:")) play(what.substring(5));
        else if (what === "all") sel.selectAll();
        else if (what === "none") sel.selectNone();
        else if (what === "more") openMenu(moreButton);
        else if (what === "edit" && bar.edit) Router.window.openHistoryEditor(sel.args(), Number(bar.count) || sel.localCount, () => sel.end());
        else if (what === "merge" && bar.merge) { mergeAsked = true; Router.window.openMerge(bar.merge.kind || kind, sel.args()); }
        else if (what.startsWith("untick:")) sel.toggle(what.substring(7), 0);
        else if (what === "removeYes") Roon.muse("playlistRemoveItems", { items: sel.sorted() });
        else if (what === "deleteYes" && bar["delete"]) Roon.muse(bar["delete"].call.method, bar["delete"].call.args || ({}));
        else console.log("press: nothing for", what);
    }
    // Screenshot hook: press Remove / Delete as soon as loomd's bar has arrived.
    property string pendingAsk: ""
    function shotAsk(which) { pendingAsk = which; }
    onFreshChanged: {
        if (!fresh || pendingAsk === "")
            return;
        const w = pendingAsk;
        pendingAsk = "";
        if (w === "delete" && bar["delete"]) ask(bar["delete"], bar["delete"].call);
        else if (w === "remove" && bar.remove) ask(bar.remove, { method: "playlistRemoveItems", args: { items: sel.sorted() } });
    }

    spacing: Kirigami.Units.smallSpacing

    // ---------------------------------------------------------------- what loomd is told
    function push() {
        if (!sel)
            return;
        if (!sel.has) {
            Roon.muse("selectionBarClear", {});
            return;
        }
        Roon.muse("selectionBar", Object.assign({ surface: surface, kind: kind, hint: { smallscreen: phone } }, sel.args()));
    }
    Timer { id: pushTimer; interval: 60; onTriggered: root.push() }
    // Coming back to a page that still has a selection: loomd's bar may be another page's by now, so say it again.
    onVisibleChanged: if (visible && sel && sel.active && sel.has) pushTimer.restart()
    Connections {
        target: Roon
        function onSelectionBarChanged() {
            if (root.visible && root.sel && root.sel.active && root.sel.has && Roon.selectionBar.surface !== undefined && Roon.selectionBar.surface !== root.surface)
                pushTimer.restart();
        }
    }
    Connections {
        target: root.sel
        function onRevisionChanged() { pushTimer.restart(); }
        function onActiveChanged() { if (root.sel.active) Router.selBar = root; }
    }
    Component.onDestruction: if (sel && sel.active) Roon.muse("selectionBarClear", {})

    function play(how) { Roon.muse("playSelection", Object.assign({ kind: pk, how: how }, sel.altArgs())); }
    // One ticked item is that item's own menu (loomd answers a list of one with the single-item menu too); more is the list menu.
    function openMenu(anchor) {
        if (!Router.window)
            return;
        const a = sel.altArgs();
        if (!sel.all && a.oids.length === 1) {
            const k0 = sel.sorted()[0];
            Router.window.openContextMenu(pk, a.oids[0], { context: menuContext, albumKey: sel.picked[k0].extra || "", playlistItem: surface === "playlist" ? k0 : "" }, anchor);
            return;
        }
        Router.window.openSelectionMenu(pk, a, Number(bar.count) || sel.localCount, { context: menuContext }, anchor, () => sel.end());
    }
    function ask(spec, call) {
        if (Router.window)
            Router.window.openBarConfirm(spec, () => { Roon.muse(call.method, call.args || ({})); sel.end(); });
    }
    Connections {
        target: Roon
        function onMergeInfoChanged() {
            if (root.mergeAsked && Roon.mergeInfo.merged === true) {
                root.mergeAsked = false;
                root.sel.end();
            }
        }
    }

    // ---------------------------------------------------------------- the bar
    Controls.ToolButton {
        icon.name: "window-close"
        text: "Clear selection"
        display: Controls.AbstractButton.IconOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.sel.end()
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
    }
    // "N selected", with Select all / Select none where the surface is a browser.
    readonly property string countLabel: fresh ? (bar.countText || "") : sel && sel.all ? "Selecting…" : (sel ? sel.localCount : 0) + " selected"
    readonly property bool hasMenu: fresh ? !!bar.selectAll : dropdown
    Controls.Label {
        visible: !root.hasMenu
        text: root.countLabel
        font.weight: Font.DemiBold
        Layout.leftMargin: Kirigami.Units.smallSpacing
    }
    Controls.ToolButton {
        id: countButton
        visible: root.hasMenu
        text: root.countLabel
        font.weight: Font.DemiBold
        Layout.minimumHeight: root.touch
        down: countMenu.visible
        Accessible.role: Accessible.ButtonMenu
        onClicked: countMenu.popup(countButton, 0, countButton.height)
        SheetMenu {
            id: countMenu
            Repeater {
                model: root.fresh && root.bar.selectMenu ? root.bar.selectMenu : [{ id: "selectAll", label: "Select all" }, { id: "selectNone", label: "Select none" }]
                delegate: Controls.MenuItem {
                    required property var modelData
                    text: modelData.label
                    icon.name: modelData.id === "selectAll" ? "edit-select-all" : "edit-select-none"
                    onTriggered: { if (modelData.id === "selectAll") root.sel.selectAll(); else root.sel.selectNone(); }
                }
            }
        }
    }
    Shortcut { sequence: "Ctrl+A"; enabled: root.visible && !!root.sel && root.sel.active; onActivated: root.sel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.visible && !!root.sel && root.sel.active; onActivated: root.sel.selectNone() }
    // Roon registers Escape to the same clear as ✕ (selectionbars.broo:111).
    Shortcut { sequence: "Escape"; enabled: root.visible && !!root.sel && root.sel.active && !(Router.window && Router.window.nowPlayingOpen); onActivated: root.sel.end() }

    // No play button left by the user's Play actions: Roon's sentence in its place.
    Controls.Label {
        visible: root.fresh && root.playItems.length === 0
        Layout.maximumWidth: Kirigami.Units.gridUnit * 18
        text: "No Play actions available - Please visit Settings to customize Play actions"
        wrapMode: Text.Wrap
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
    }
    // Play: the main button is the first default entry (the user's one-click action), the arrow opens the play menu.
    RowLayout {
        visible: root.fresh && root.playItems.length > 0
        spacing: 0
        Controls.Button {
            id: playMain
            highlighted: root.mainPlay !== null
            enabled: root.mainPlay !== null
            icon.name: root.mainPlay ? (root.icons[root.mainPlay.how] || "media-playback-start") : "media-playback-start"
            text: root.mainPlay ? root.mainPlay.label : "Play"
            display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
            Layout.minimumHeight: root.touch
            Layout.minimumWidth: root.touch
            onClicked: root.play(root.mainPlay.how)
            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.narrow)
            Controls.ToolTip.text: root.mainPlay ? root.mainPlay.label : ""
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        Controls.Button {
            id: playArrow
            visible: root.playItems.length > 1
            highlighted: true
            icon.name: "arrow-down"
            text: "Play options"
            display: Controls.AbstractButton.IconOnly
            Layout.leftMargin: 1
            Layout.preferredWidth: implicitHeight
            Layout.minimumHeight: root.touch
            down: playMenu.visible
            Accessible.role: Accessible.ButtonMenu
            onClicked: playMenu.popup(playArrow, 0, playArrow.height)
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        SheetMenu {
            id: playMenu
            Repeater {
                model: root.playItems
                delegate: Controls.MenuItem {
                    required property var modelData
                    text: modelData.label
                    icon.name: root.icons[modelData.how] || ""
                    onTriggered: root.play(modelData.how)
                }
            }
        }
    }
    Controls.ToolButton {
        id: moreButton
        visible: root.fresh && root.bar.more !== false
        icon.name: "overflow-menu"
        text: "More"
        display: Controls.AbstractButton.IconOnly
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.openMenu(moreButton)
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
    // The surface's own buttons: Edit (History), Merge, Remove, Delete.
    Controls.ToolButton {
        visible: root.fresh && !!root.bar.edit
        icon.name: "document-edit"
        text: root.bar.edit ? root.bar.edit.label : "Edit"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: Router.window.openHistoryEditor(root.sel.args(), Number(root.bar.count) || root.sel.localCount, () => root.sel.end())
        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.narrow)
        Controls.ToolTip.text: text
    }
    Controls.ToolButton {
        visible: root.fresh && !!root.bar.merge
        icon.name: "merge"
        text: root.bar.merge ? root.bar.merge.label : "Merge"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: {
            root.mergeAsked = true;
            Router.window.openMerge(root.bar.merge.kind || root.kind, root.sel.args());
        }
        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.narrow)
        Controls.ToolTip.text: text
    }
    Controls.ToolButton {
        visible: root.fresh && !!root.bar.remove
        icon.name: "list-remove"
        text: root.bar.remove ? root.bar.remove.label : "Remove"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: {
            root.ask(root.bar.remove, { method: "playlistRemoveItems", args: { items: root.sel.sorted() } });
        }
        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.narrow)
        Controls.ToolTip.text: text
    }
    Controls.ToolButton {
        visible: root.fresh && !!root.bar["delete"]
        enabled: !root.bar["delete"] || root.bar["delete"].enabled !== false
        icon.name: "edit-delete"
        text: root.bar["delete"] ? root.bar["delete"].label : "Delete"
        display: root.narrow ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        Layout.minimumHeight: root.touch
        Layout.minimumWidth: root.touch
        onClicked: root.ask(root.bar["delete"], root.bar["delete"].call)
        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.narrow)
        Controls.ToolTip.text: text
    }
    Item { Layout.fillWidth: true }
}
