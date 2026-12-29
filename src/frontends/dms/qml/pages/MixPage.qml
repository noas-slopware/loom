import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Daily Mix page (component_mix_details): the cover, small caps "Daily Mix", "<subject> Mix",
// the touchstones, "N tracks" and the length; the play buttons over the whole mix; "Save" (popup_save_mix:
// "Rename playlist", Name, the folder, Save / Cancel); the tracks with Title / Artist / Album / Length.
// Data: openMix {oid} -> prop `mix`, list:mixItems.
DFlickable {
    id: root
    property string oid: ""
    readonly property var mix: Roon.mix || ({})
    readonly property var items: Roon.list("mixItems")
    readonly property real margin: Style.spacingXL
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
    Component.onCompleted: if (oid && String(mix.oid || "") !== oid) Roon.muse("openMix", { oid: oid })
    function lengthText(s) {
        s = Math.round(s || 0);
        if (s < 3600) return Math.round(s / 60) + " minutes";
        const h = Math.floor(s / 3600), m = Math.round((s % 3600) / 60);
        return h + (h === 1 ? " hour" : " hours") + (m ? " " + m + " minutes" : "");
    }
    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingL
        Item { width: 1; height: Style.spacingL }
        LoadingState { visible: !!root.mix.loading; width: parent.width }
        EmptyState {
            visible: !root.mix.loading && (!!root.mix.error || (!root.mix.title && !!root.mix.status && root.mix.status !== "ok"))
            width: parent.width
            icon: "error"
            text: root.mix.error || "There was an error loading your mix."
        }
        Rectangle {
            visible: !!root.mix.title
            width: parent.width
            height: Ui.compact ? hc.height + head.height + Style.spacingL : Math.max(hc.height, head.height)
            color: "transparent"
            CoverArt {
                id: hc
                width: Ui.compact ? Math.min(Ui.heroCover, parent.width) : Ui.heroCover
                height: width
                imageKey: root.mix.image || (root.mix.images || [])[0] || ""
                requestSize: 600
                radius: Style.cornerRadiusL
                placeholderIcon: "queue_music"
            }
            Column {
                id: head
                x: Ui.compact ? 0 : hc.width + Style.spacingXL
                y: Ui.compact ? hc.height + Style.spacingL : Math.max(0, (hc.height - height) / 2)
                width: parent.width - x
                spacing: Style.spacingS
                LineText { text: (root.mix.label || "Daily Mix").toUpperCase(); font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; font.letterSpacing: 1; color: Style.primary }
                LineText {
                    width: parent.width
                    text: root.mix.title || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.titleSize
                    wrapMode: Text.WordWrap
                }
                LineText {
                    width: parent.width
                    visible: text !== ""
                    text: typeof root.mix.touchstones === "string" ? root.mix.touchstones : Array.prototype.map.call(root.mix.touchstones || [], t => typeof t === "string" ? t : (t.name || "")).join(", ")
                    color: Style.onSurfaceVariant
                    wrapMode: Text.WordWrap
                }
                LineText {
                    text: [root.mix.counts || (root.mix.trackCount === 1 ? "1 track" : (root.mix.trackCount || 0) + " tracks"), root.mix.lengthSeconds ? root.lengthText(root.mix.lengthSeconds) : ""].filter(x => !!x).join(" / ")
                    color: Style.onSurfaceVariant
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    topPadding: Style.spacingS
                    LoomSplitButton {
                        // Settings > Play actions, "Playlists and mixes".
                        readonly property var spec: Ui.playButton("playlists")
                        visible: !spec.empty
                        text: spec.text
                        iconName: spec.icon
                        hasMenu: spec.hasMenu
                        menuItems: spec.menu
                        onClicked: Roon.playHome("mix", root.oid, spec.first)
                        onMenuTriggered: a => Roon.playHome("mix", root.oid, a)
                    }
                    LoomButton { variant: "tonal"; iconName: "playlist_add"; text: "Save"; onClicked: saveDlg.get().begin() }
                }
            }
        }
        LineText {
            visible: !!root.mix.itemsError
            width: parent.width
            text: root.mix.itemsError || ""
            color: Style.error
            wrapMode: Text.WordWrap
        }
        // Column labels and the tracks.
        Row {
            visible: root.items.count > 0 && !Ui.compact
            width: parent.width
            leftPadding: Style.spacingL + 44 + Style.spacingM
            LineText { width: (parent.width - 200) * 0.4; text: "Title"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: (parent.width - 200) * 0.3; text: "Artist"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: (parent.width - 200) * 0.3; text: "Album"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { text: "Length"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        }
        Repeater {
            model: root.items
            delegate: ListRow {
                id: mr
                required property var model
                required property int index
                readonly property var r: root.items.get(index) || ({})
                width: col.width
                height: 60
                first: index === 0
                last: index === root.items.count - 1
                menuKind: "track"
                menuOid: String(r.oid || "")
                onClicked: Ui.itemMenu("track", String(r.oid || ""), mrMore, { title: r.title || "", subtitle: r.artist || "", image: r.image || "" })
                CoverArt { id: mcov; width: 44; height: 44; imageKey: mr.r.image || ""; radius: Style.cornerRadiusS; anchors.verticalCenter: parent.verticalCenter }
                Row {
                    anchors.left: mcov.right
                    anchors.leftMargin: Style.spacingM
                    anchors.right: mrPlay.left
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: width - 60
                    LineText { width: Ui.compact ? parent.w : parent.w * 0.4; text: (mr.r.title || "") + (mr.r.isLive ? " Live" : ""); font.weight: Style.fontWeightMedium }
                    LinkText {
                        visible: !Ui.compact
                        width: parent.w * 0.3
                        text: mr.r.artist || ""
                        linkEnabled: !!(mr.r.artists || [])[0]
                        onActivated: Window.window.openArtist(mr.r.artists[0].key)
                    }
                    LinkText {
                        visible: !Ui.compact
                        width: parent.w * 0.3
                        text: mr.r.album || ""
                        linkEnabled: !!mr.r.albumKey
                        onActivated: Window.window.openAlbum(mr.r.albumKey)
                    }
                    LineText { width: 60; horizontalAlignment: Text.AlignRight; text: mr.r.trailing || (mr.r.length ? Ui.formatTime(mr.r.length) : ""); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                }
                // Roon's "play from here": PlayMix from_index (a mixItems row's `index`).
                LoomIconButton {
                    id: mrPlay
                    anchors.right: mrMore.left
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "play_arrow"
                    tooltipText: "Play from here"
                    onClicked: Roon.muse("playHome", { kind: "mix", oid: root.oid, how: "now", from: mr.r.index !== undefined ? mr.r.index : mr.index })
                }
                LoomIconButton {
                    id: mrMore
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "more_horiz"
                    tooltipText: "More"
                    onClicked: Ui.itemMenu("track", String(mr.r.oid || ""), mrMore, { title: mr.r.title || "", subtitle: mr.r.artist || "", image: mr.r.image || "" })
                }
            }
        }
    }
    // popup_save_mix.
    Lazy {
        id: saveDlg
        LoomDialog {
            id: saveDlg
            heading: "Rename playlist"
            dialogWidth: 420
            property string folder: ""
            property string folderName: "All playlists"
            property bool asked: false
            function begin() { nameField.text = root.mix.saveName || ("Daily Mix: " + (root.mix.subject || "")); folder = ""; folderName = "All playlists"; asked = false; open(); }
            LoomTextField { id: nameField; width: parent.width; labelText: "Name"; isError: saveDlg.asked && text.trim() === "" }
            LineText { visible: saveDlg.asked && nameField.text.trim() === ""; text: "Enter a valid name"; color: Style.error }
            LineText { visible: !!root.mix.saveError; width: parent.width; text: root.mix.saveError || ""; color: Style.error; wrapMode: Text.WordWrap }
            Row {
                spacing: Style.spacingM
                DIcon { size: Style.iconSize; name: "folder"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                LineText { text: saveDlg.folderName; anchors.verticalCenter: parent.verticalCenter }
                LoomButton {
                    id: folderBtn
                    variant: "text"; text: "Select Folder"
                    onClicked: folderMenu.open()
                    ActionMenu {
                        id: folderMenu
                        y: folderBtn.height
                        items: [{ text: "All playlists", action: "" }].concat((Roon.playlistFolders || []).map(f => ({ text: f.name || f.title || "", action: String(f.id || f.oid || "") })))
                        onTriggered: a => { saveDlg.folder = a; const f = (Roon.playlistFolders || []).find(x => String(x.id || x.oid || "") === a); saveDlg.folderName = f ? (f.name || f.title) : "All playlists"; }
                    }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: saveDlg.close() },
                LoomButton {
                    variant: "filled"; text: "Save"
                    onClicked: {
                        saveDlg.asked = true;
                        if (nameField.text.trim() === "") return;
                        const a = { oid: root.oid, name: nameField.text.trim() };
                        if (saveDlg.folder !== "") a.folder = saveDlg.folder;
                        Roon.muse("saveMix", a);
                        saveDlg.close();
                    }
                }
            ]
        }
    }
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: root; title: root.mix.title || ""; overline: root.mix.label || "Daily Mix" }
}
