import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Daily Mix page (component_mix_details): the cover, small caps "Daily Mix", "<subject> Mix",
// the touchstones, "N tracks" and the length; the play buttons over the whole mix; "Save" (popup_save_mix:
// "Rename playlist", Name, the folder, Save / Cancel); the tracks with Title / Artist / Album / Length.
// Data: openMix {oid} -> prop `mix`, list:mixItems.
Flickable {
    id: root
    property string oid: ""
    readonly property var mix: Roon.mix || ({})
    readonly property var items: Roon.list("mixItems")
    readonly property real margin: Ui.spacingXL
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}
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
        spacing: Ui.spacingL
        Item { width: 1; height: Ui.spacingL }
        BusyIndicator { visible: !!root.mix.loading; running: visible; anchors.horizontalCenter: parent.horizontalCenter }
        StyledText {
            visible: !root.mix.loading && (!!root.mix.error || (!root.mix.title && root.mix.status && root.mix.status !== "ok"))
            width: parent.width
            text: root.mix.error || "There was an error loading your mix."
            color: Theme.error
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Rectangle {
            visible: !!root.mix.title
            width: parent.width
            height: Ui.compact ? hc.height + head.height + Ui.spacingL * 3 : Math.max(hc.height, head.height) + Ui.spacingL * 2
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            CoverArt {
                id: hc
                x: Ui.spacingL; y: Ui.spacingL
                width: Ui.compact ? Math.min(220, parent.width - Ui.spacingL * 2) : 240
                height: width
                imageKey: root.mix.image || (root.mix.images || [])[0] || ""
                requestSize: 600
                radius: Theme.radius("l")
                placeholderIcon: "queue_music"
            }
            Column {
                id: head
                x: Ui.compact ? Ui.spacingL : hc.x + hc.width + Ui.spacingXL
                y: Ui.compact ? hc.y + hc.height + Ui.spacingL : Ui.spacingL + Math.max(0, hc.height - height)
                width: parent.width - x - Ui.spacingL
                spacing: Ui.spacingS
                StyledText { text: (root.mix.label || "Daily Mix").toUpperCase(); font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; font.letterSpacing: 1; color: Theme.primary }
                StyledText {
                    width: parent.width
                    text: root.mix.title || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplayMedium
                    wrapMode: Text.WordWrap
                }
                StyledText {
                    width: parent.width
                    visible: text !== ""
                    text: typeof root.mix.touchstones === "string" ? root.mix.touchstones : Array.prototype.map.call(root.mix.touchstones || [], t => typeof t === "string" ? t : (t.name || "")).join(", ")
                    color: Theme.onSurfaceVariant
                    wrapMode: Text.WordWrap
                }
                StyledText {
                    text: [root.mix.counts || (root.mix.trackCount === 1 ? "1 track" : (root.mix.trackCount || 0) + " tracks"), root.mix.lengthSeconds ? root.lengthText(root.mix.lengthSeconds) : ""].filter(x => !!x).join(" / ")
                    color: Theme.onSurfaceVariant
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    topPadding: Ui.spacingS
                    DSplitButton {
                        text: "Play now"
                        iconName: "play_arrow"
                        menuItems: [
                            { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                            { text: "Add next", icon: "playlist_play", action: "next" },
                            { text: "Queue", icon: "queue_music", action: "queue" },
                            { text: "Start radio", icon: "radio", action: "radio" }
                        ]
                        onClicked: Roon.playHome("mix", root.oid, "now")
                        onMenuTriggered: a => Roon.playHome("mix", root.oid, a)
                    }
                    DButton { variant: "tonal"; iconName: "playlist_add"; text: "Save"; onClicked: saveDlg.begin() }
                }
            }
        }
        StyledText {
            visible: !!root.mix.itemsError
            width: parent.width
            text: root.mix.itemsError || ""
            color: Theme.error
            wrapMode: Text.WordWrap
        }
        // Column labels and the tracks.
        Row {
            visible: root.items.count > 0 && !Ui.compact
            width: parent.width
            leftPadding: Ui.spacingL + 44 + Ui.spacingM
            StyledText { width: (parent.width - 200) * 0.4; text: "Title"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: (parent.width - 200) * 0.3; text: "Artist"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: (parent.width - 200) * 0.3; text: "Album"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { text: "Length"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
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
                CoverArt { id: mcov; width: 44; height: 44; imageKey: mr.r.image || ""; radius: Theme.radius("s"); anchors.verticalCenter: parent.verticalCenter }
                Row {
                    anchors.left: mcov.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: mrPlay.left
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: width - 60
                    StyledText { width: Ui.compact ? parent.w : parent.w * 0.4; text: (mr.r.title || "") + (mr.r.isLive ? " Live" : ""); font.weight: Ui.fontWeightMedium }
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
                    StyledText { width: 60; horizontalAlignment: Text.AlignRight; text: mr.r.trailing || (mr.r.length ? Ui.formatTime(mr.r.length) : ""); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                // Roon's "play from here": PlayMix from_index (a mixItems row's `index`).
                DIconButton {
                    id: mrPlay
                    anchors.right: mrMore.left
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "play_arrow"
                    tooltip: "Play from here"
                    onClicked: Roon.muse("playHome", { kind: "mix", oid: root.oid, how: "now", from: mr.r.index !== undefined ? mr.r.index : mr.index })
                }
                DIconButton {
                    id: mrMore
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "more_horiz"
                    tooltip: "More"
                    onClicked: Ui.itemMenu("track", String(mr.r.oid || ""), mrMore, { title: mr.r.title || "", subtitle: mr.r.artist || "", image: mr.r.image || "" })
                }
            }
        }
    }
    // popup_save_mix.
    DDialog {
        id: saveDlg
        heading: "Rename playlist"
        dialogWidth: 420
        property string folder: ""
        property string folderName: "All playlists"
        property bool asked: false
        function begin() { nameField.text = root.mix.saveName || ("Daily Mix: " + (root.mix.subject || "")); folder = ""; folderName = "All playlists"; asked = false; open(); }
        DTextField { id: nameField; width: parent.width; label: "Name"; error: saveDlg.asked && text.trim() === "" }
        StyledText { visible: saveDlg.asked && nameField.text.trim() === ""; text: "Enter a valid name"; color: Theme.error }
        StyledText { visible: !!root.mix.saveError; width: parent.width; text: root.mix.saveError || ""; color: Theme.error; wrapMode: Text.WordWrap }
        Row {
            spacing: Ui.spacingM
            DIcon { name: "folder"; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            StyledText { text: saveDlg.folderName; anchors.verticalCenter: parent.verticalCenter }
            DButton {
                id: folderBtn
                variant: "text"; text: "Select Folder"
                onClicked: folderMenu.open()
                DMenu {
                    id: folderMenu
                    y: folderBtn.height
                    items: [{ text: "All playlists", action: "" }].concat((Roon.playlistFolders || []).map(f => ({ text: f.name || f.title || "", action: String(f.id || f.oid || "") })))
                    onTriggered: a => { saveDlg.folder = a; const f = (Roon.playlistFolders || []).find(x => String(x.id || x.oid || "") === a); saveDlg.folderName = f ? (f.name || f.title) : "All playlists"; }
                }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: saveDlg.close() },
            DButton {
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
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: root; title: root.mix.title || ""; overline: root.mix.label || "Daily Mix" }
}
