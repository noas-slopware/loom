import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's tag details: the tag's icon, name and what it holds ("4 albums, 2 tracks"), Play now split
// (Shuffle, Start radio) and Filter; then one section per kind in Roon's card order: albums, artists,
// composers, tracks, genres, compositions, tags, playlists. ⋮: Rename, Make shared / Assign to my
// profile, Delete (confirmed).
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string tagId: ""
    property string filter: ""
    property bool filtering: false
    property int revision: 0
    readonly property string id_: tagId !== "" ? tagId : (navArgs && navArgs.id ? String(navArgs.id) : "")

    readonly property var info: Roon.tagInfo || ({})
    readonly property var items: Roon.list("tagItems")
    readonly property bool current: info.id === id_
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property string tagOid: info.oid || info.id || id_

    title: current && info.name ? info.name : "Tag"

    // Which tag the Core was last asked for (the id comes from tagId or navArgs, set one after the other).
    property string asked: ""
    function reload() { if (id_ !== "") { asked = id_; Roon.openTag(id_); } }
    function sync() {
        if (id_ !== "" && id_ !== asked) {
            filter = "";
            filtering = false;
            reload();
        }
    }
    Component.onCompleted: sync()
    onTagIdChanged: sync()
    onNavArgsChanged: sync()

    Connections {
        target: page.items
        function onCountChanged() { page.revision++; }
        function onDataChanged() { page.revision++; }
    }

    function rowsOf(kind) {
        const out = [];
        if (!current || !items)
            return out;
        const f = filter.trim().toLowerCase();
        for (let i = 0; i < items.count; i++) {
            const r = items.get(i);
            if (r.kind !== kind)
                continue;
            if (f !== "" && (r.title || "").toLowerCase().indexOf(f) < 0 && (r.subtitle || "").toLowerCase().indexOf(f) < 0)
                continue;
            out.push(r);
        }
        return out;
    }
    // Roon's subtitle: what it holds ("4 albums, 2 tracks, 1 artist").
    readonly property string summary: {
        const c = info.counts || {};
        const names = [["album", "album", "albums"], ["artist", "artist", "artists"], ["composer", "composer", "composers"],
                       ["track", "track", "tracks"], ["genre", "genre", "genres"], ["work", "composition", "compositions"],
                       ["tag", "tag", "tags"], ["playlist", "playlist", "playlists"]];
        const parts = [];
        for (const [k, one, many] of names)
            if (c[k])
                parts.push(c[k] + " " + (c[k] === 1 ? one : many));
        return parts.join(", ");
    }
    readonly property var sections: {
        page.revision;
        page.filter;
        page.current;
        return [
            { kind: "album", title: "Albums", rows: rowsOf("album") },
            { kind: "artist", title: "Artists", rows: rowsOf("artist") },
            { kind: "composer", title: "Composers", rows: rowsOf("composer") },
            { kind: "track", title: "Tracks", rows: rowsOf("track") },
            { kind: "genre", title: "Genres", rows: rowsOf("genre") },
            { kind: "work", title: "Compositions", rows: rowsOf("work") },
            { kind: "tag", title: "Tags", rows: rowsOf("tag") },
            { kind: "playlist", title: "Playlists", rows: rowsOf("playlist") }
        ].filter(s => s.rows.length > 0);
    }
    readonly property string subtitle: {
        if (!current || info.state === "loading")
            return "Loading…";
        const bits = [];
        if (info.smart) bits.push("Smart tag");
        if (info.shared) bits.push("Shared");
        if (summary) bits.push(summary);
        return bits.join(" · ");
    }

    Controls.Menu {
        id: tagMenu
        Controls.MenuItem { text: "Rename tag…"; icon.name: "edit-rename"; onTriggered: { renameField.text = page.info.name || ""; renameDialog.open(); } }
        Controls.MenuItem {
            text: page.info.shared ? "Assign to my profile" : "Make shared (all profiles)"
            icon.name: page.info.shared ? "user" : "group"
            onTriggered: {
                if (page.info.shared) {
                    const prof = (Roon.profiles || []).find(p => p.id === Roon.profileId);
                    Roon.setTagOwner(page.tagOid, prof ? String(prof.oid || prof.id || "") : "");
                } else {
                    Roon.setTagOwner(page.tagOid, "");
                }
            }
        }
        Controls.MenuSeparator {}
        Controls.MenuItem { text: "Delete tag…"; icon.name: "edit-delete"; onTriggered: Router.window.confirmDeleteTag(page.tagOid, page.info.name || "") }
    }

    Kirigami.Dialog {
        id: renameDialog
        title: "Rename tag"
        standardButtons: Kirigami.Dialog.NoButton
        padding: Kirigami.Units.largeSpacing
        preferredWidth: Kirigami.Units.gridUnit * 22
        onOpened: { renameField.forceActiveFocus(); renameField.selectAll(); }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: renameDialog.close() },
            Kirigami.Action {
                text: "Save"
                icon.name: "document-save"
                enabled: renameField.text.trim() !== ""
                onTriggered: { Roon.renameTag(page.tagOid, renameField.text.trim()); renameDialog.close(); }
            }
        ]
        Controls.TextField {
            id: renameField
            placeholderText: "Tag name"
            onAccepted: if (text.trim() !== "") { Roon.renameTag(page.tagOid, text.trim()); renameDialog.close(); }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5

        // ------------------------------------------------------------ hero
        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit * 1.5
            rowSpacing: Kirigami.Units.largeSpacing
            Rectangle {
                Layout.alignment: page.narrow ? Qt.AlignHCenter : Qt.AlignTop
                Layout.preferredWidth: Kirigami.Units.gridUnit * (page.narrow ? 7 : 9)
                Layout.preferredHeight: Layout.preferredWidth
                radius: Kirigami.Units.cornerRadius * 2
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.18)
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: parent.width * 0.5
                    height: width
                    source: page.info.smart ? "tag-symbolic" : "tag"
                    color: Kirigami.Theme.highlightColor
                    isMask: true
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: page.narrow ? Qt.AlignTop : Qt.AlignVCenter
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: page.current && page.info.name ? page.info.name : (page.info.state === "notfound" ? "Tag" : "")
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Controls.Label {
                    Layout.fillWidth: true
                    text: page.subtitle
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.disabledTextColor
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    visible: page.current && page.info.state === "ready"
                    spacing: Kirigami.Units.smallSpacing
                    PlaySplitButton {
                        visible: !!page.info.smart || (page.info.count || 0) > 0
                        kind: "tag"
                        onPlay: how => Roon.playTag(how)
                    }
                    Controls.ToolButton {
                        id: moreButton
                        visible: !page.info.smart
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        down: tagMenu.visible
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: tagMenu.popup(moreButton, 0, moreButton.height)
                    }
                }
                Kirigami.SearchField {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                    visible: page.current && page.info.state === "ready" && (page.info.count || 0) > 0
                    placeholderText: "Filter"
                    text: page.filter
                    onTextEdited: page.filter = text
                    onAccepted: page.filter = text
                }
            }
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !page.current || page.info.state === "loading"
            running: visible
        }
        EmptyState {
            Layout.fillWidth: true
            visible: page.current && (page.info.state === "notfound" || page.info.state === "error"
                     || (page.info.state === "ready" && (page.info.smart || page.info.count === 0 || page.sections.length === 0)))
            iconName: page.info.smart ? "tag-symbolic" : "tag"
            text: page.info.state === "notfound" ? "This tag was not found in your library."
                : page.info.state === "error" ? "Roon couldn't open this tag (" + (page.info.status || "") + ")."
                : page.info.smart ? "Roon fills this smart tag from its rules."
                : page.filter !== "" ? "Nothing in this tag matches “" + page.filter + "”."
                : "This tag is empty."
            hint: page.info.smart ? "Play it to hear what it holds right now."
                : page.info.state === "ready" && page.filter === "" ? "Add albums, tracks or artists to it from their pages." : ""
        }

        Repeater {
            model: page.sections
            delegate: ColumnLayout {
                id: section
                required property var modelData
                readonly property string kind: modelData.kind
                readonly property bool grid: kind === "album" || kind === "artist" || kind === "composer"
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 2
                        text: section.modelData.title
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        text: section.modelData.rows.length
                        color: Kirigami.Theme.disabledTextColor
                        font.features: { "tnum": 1 }
                    }
                }
                AlbumFlowGrid {
                    Layout.fillWidth: true
                    visible: section.grid
                    people: section.kind !== "album"
                    rows: section.grid ? section.modelData.rows.map(r => Object.assign({}, r, { artist: r.subtitle || "", format: r.detail || "" })) : []
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !section.grid
                    spacing: 0
                    Repeater {
                        model: section.grid ? [] : section.modelData.rows
                        delegate: ColumnLayout {
                            id: rowEntry
                            required property var modelData
                            readonly property bool playing: section.kind === "track" && !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.ItemDelegate {
                                id: tagRow
                                Layout.fillWidth: true
                                highlighted: rowEntry.playing
                                onPressed: hold.consumed = false
                                ContextTrigger {
                                    id: hold
                                    menuKind: section.kind === "track" || section.kind === "playlist" || section.kind === "work" ? section.kind : ""
                                    menuOid: rowEntry.modelData.oid || ""
                                    menuHint: ({ title: rowEntry.modelData.title || "", subtitle: rowEntry.modelData.subtitle || "", image: rowEntry.modelData.image || "" })
                                }
                                onClicked: {
                                    if (hold.consumed)
                                        return;
                                    const r = rowEntry.modelData;
                                    switch (section.kind) {
                                    case "track": Roon.trackAction(r.oid, "now"); break;
                                    case "playlist": Router.go("playlist", r.oid); break;
                                    case "genre": Router.go("genre", r.title); break;
                                    case "tag": Router.go("tag", r.key); break;
                                    case "work": Router.go("work", r.key); break;
                                    }
                                }
                                contentItem: RowLayout {
                                    spacing: Kirigami.Units.largeSpacing
                                    Item {
                                        visible: section.kind === "track"
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                        NowPlayingBars { anchors.centerIn: parent; visible: rowEntry.playing }
                                        Kirigami.Icon {
                                            anchors.fill: parent
                                            visible: !rowEntry.playing
                                            source: "media-playback-start"
                                            color: Kirigami.Theme.highlightColor
                                            isMask: true
                                        }
                                    }
                                    CoverImage {
                                        visible: section.kind === "track" || section.kind === "playlist"
                                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.6
                                        imageKey: rowEntry.modelData.image || ""
                                        requestSize: 120
                                        fallbackIcon: section.kind === "playlist" ? "view-media-playlist" : "media-optical-audio"
                                    }
                                    Rectangle {
                                        visible: !(section.kind === "track" || section.kind === "playlist")
                                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.6
                                        radius: Kirigami.Units.cornerRadius
                                        color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.18)
                                        Kirigami.Icon {
                                            anchors.centerIn: parent
                                            width: Kirigami.Units.iconSizes.smallMedium
                                            height: width
                                            source: section.kind === "genre" ? "view-list-details" : section.kind === "work" ? "folder-music" : "tag"
                                            color: Kirigami.Theme.highlightColor
                                            isMask: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: rowEntry.modelData.title || ""
                                            elide: Text.ElideRight
                                            color: rowEntry.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                        }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            visible: text !== ""
                                            text: [rowEntry.modelData.subtitle || "", rowEntry.modelData.detail || ""].filter(s => s !== "").join(" · ")
                                            elide: Text.ElideRight
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                    }
                                    Controls.Label {
                                        visible: text !== ""
                                        text: rowEntry.modelData.trailing || ""
                                        color: Kirigami.Theme.disabledTextColor
                                        font.features: { "tnum": 1 }
                                    }
                                    Controls.ToolButton {
                                        visible: section.kind === "track"
                                        icon.name: "overflow-menu"
                                        text: "More"
                                        display: Controls.AbstractButton.IconOnly
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: text
                                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                        onClicked: Router.window.openContextMenu("track", rowEntry.modelData.oid, {
                                            title: rowEntry.modelData.title || "", subtitle: rowEntry.modelData.subtitle || "", image: rowEntry.modelData.image || "" })
                                    }
                                }
                            }
                            Kirigami.Separator { Layout.fillWidth: true; opacity: 0.4 }
                        }
                    }
                }
            }
        }
    }
}
