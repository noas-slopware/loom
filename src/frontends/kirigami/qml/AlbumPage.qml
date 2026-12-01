import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Album page, Roon's: cover + date, title, album artists (each a link), type and genre chips,
// Play now split, heart, Listen Later, tags, ⋮; the review beside its facts; tabs Tracks / Credits /
// Versions; under the list "More from <artist> in your library", Recommended for you, Similar albums.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string tab: "tracks"
    property var versionSel: []                // library versions ticked for "Group selected versions" (oids)
    property var creditFilter: null            // { name, tracks: [oid] }: the Tracks tab narrowed to one person's tracks

    // Roon.album is one global: it is this page's only once it carries this page's key.
    readonly property bool current: !navArgs || !navArgs.key || String(Roon.album.key || "") === String(navArgs.key)
    readonly property var a: current ? (Roon.album || ({})) : ({})
    readonly property bool loaded: !!a.title
    readonly property var tracks: a.tracks || []
    readonly property var credits: a.credited || []
    readonly property var versions: a.versions || []
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property real coverSize: narrow ? Math.min(width - Kirigami.Units.gridUnit * 3, Kirigami.Units.gridUnit * 16) : Kirigami.Units.gridUnit * 15
    // The track toolbar: Focus (one person's tracks, see creditFilter), a disc, the heart, and a text Filter.
    property int discFilter: 0                 // 0 = all discs
    property bool heartOnly: false
    property string trackFilter: ""
    // Roon's selection bar for the track list: tracks keyed by oid.
    property bool selectMode: false
    property var selected: ({})
    readonly property int selCount: Object.keys(selected).length
    function toggleSel(oid) {
        const k = String(oid || "");
        if (k === "")
            return;
        const s = Object.assign({}, selected);
        if (s[k]) delete s[k]; else s[k] = true;
        selected = s;
    }
    function selectAll() {
        const s = {};
        for (const x of shownTracks) if (x.t.oid) s[String(x.t.oid)] = true;
        selected = s;
    }
    function endSelect() { selected = ({}); selectMode = false; }
    function selectedTrack() {
        for (const x of shownTracks) if (x.t.oid && selected[String(x.t.oid)]) return Object.assign({ subtitle: a.artist || "", image: a.image || "", albumKey: a.key }, x.t);
        return null;
    }
    // Screenshot hook: the selection bar with n tracks ticked.
    function shotBar(n) { selectMode = true; for (let i = 0; i < (Number(n) || 1); i++) toggleSel(tracks[i + 1] ? tracks[i + 1].oid : ""); }
    Shortcut { sequence: "Ctrl+A"; enabled: page.selectMode && page.visible; onActivated: page.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: page.selectMode && page.visible; onActivated: page.selected = ({}) }
    readonly property var shownTracks: tracks.map((t, i) => ({ t: t, i: i }))
        .filter(x => !creditFilter || creditFilter.tracks.indexOf(String(x.t.oid)) >= 0)
        .filter(x => discFilter === 0 || (Number(x.t.disc) || 1) === discFilter)
        .filter(x => !heartOnly || !!x.t.favorite)
        .filter(x => trackFilter.trim() === "" || [x.t.title, (x.t.performedBy || []).map(p => p.name).join(" ")].join(" ").toLowerCase().indexOf(trackFilter.trim().toLowerCase()) >= 0)
    readonly property int discCount: {
        let m = 1;
        for (const t of tracks)
            m = Math.max(m, Number(t.disc) || 1);
        return m;
    }
    readonly property string metaLine: [
        a.lengthSeconds ? Ui.lengthText(a.lengthSeconds) : "",
        a.typeName || "",
        a.formatLong || a.formatName || "",
        a.dynamicRange || "",
        a.added ? "Added " + a.added : ""].filter(s => s !== "").join("  |  ")

    title: a.title || "Album"

    // Screenshot hook ("album@shotMenu"): the album's ⋯ menu.
    function shotMenu() { Router.window.openContextMenu("album", "", { context: "albumPage", header: true, local: true, inLibrary: true, title: a.title || "", subtitle: a.artist || "", image: a.image || "", artists: a.artists || [] }); }
    function reload() {
        if (navArgs && navArgs.key)
            Roon.openAlbum(String(navArgs.key));
    }
    function selectTab(id) {
        if (id === tab)
            return;
        tab = id;
        Router.window.setArgs({ key: navArgs ? navArgs.key : "", tab: id });
    }
    onNavArgsChanged: {
        const t = navArgs && navArgs.tab ? String(navArgs.tab) : "";
        if (t !== "")
            tab = t;
    }
    // Roon's "N tracks" under a person on the Credits tab: the Tracks tab, narrowed to them.
    function showCreditedTracks(person) {
        creditFilter = { name: person.name, tracks: (person.tracks || []).map(String) };
        selectTab("tracks");
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5

        GridLayout {
            Layout.fillWidth: true
            columns: page.narrow ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit * 1.5
            rowSpacing: Kirigami.Units.largeSpacing

            CoverImage {
                Layout.alignment: page.narrow ? Qt.AlignHCenter : Qt.AlignTop
                Layout.preferredWidth: page.coverSize
                Layout.preferredHeight: page.coverSize
                imageKey: page.a.image || ""
                requestSize: 600
                radius: Kirigami.Units.cornerRadius * 2
                shadow: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: page.narrow ? Qt.AlignTop : Qt.AlignBottom
                spacing: Kirigami.Units.smallSpacing

                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.a.date || page.a.releaseDate || page.a.year || ""
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: page.loaded ? page.a.title : "Loading the album…"
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                LinkLine {
                    Layout.fillWidth: true
                    links: page.a.artists || []
                    kind: "artist"
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                    color: Kirigami.Theme.textColor
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: (page.a.artists || []).length === 0 && !!page.a.artist
                    text: page.a.artist || ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                    wrapMode: Text.Wrap
                }
                Flow {
                    Layout.fillWidth: true
                    visible: !!page.a.typeName || (page.a.genres || []).length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        visible: !!page.a.typeName
                        height: Kirigami.Units.gridUnit * 1.8
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: Kirigami.Units.smallSpacing
                        text: page.a.typeName || ""
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Repeater {
                        model: page.a.genres || []
                        delegate: Kirigami.Chip {
                            required property string modelData
                            text: modelData
                            closable: false
                            onClicked: Router.go("genre", modelData)
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing
                    visible: page.loaded
                    PlaySplitButton {
                        kind: "album"
                        onPlay: how => Roon.playAlbum(page.a.key, how)
                    }
                    HeroHeart {
                        on: !!page.a.favorite
                        onClicked: Roon.albumAction(on ? "unfavorite" : "favorite")
                    }
                    Controls.ToolButton {
                        icon.name: "chronometer"
                        text: "Listen Later"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Roon.albumAction("listenLater")
                    }
                    Controls.ToolButton {
                        icon.name: "tag"
                        text: "Tags"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Router.window.openTagPicker("album")
                    }
                    Controls.ToolButton {
                        icon.name: "overflow-menu"
                        text: "More"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: Router.window.openContextMenu("album", "", { context: "albumPage", header: true, title: page.a.title || "", subtitle: page.a.artist || "",
                                                                                 image: page.a.image || "", artists: page.a.artists || [] })
                    }
                }
                // This profile's rating (half stars, Roon's 0..10; clicking the same rating clears it) and
                // the Pick badge; "Hidden" marks an album Roon is not showing in the library.
                Flow {
                    Layout.fillWidth: true
                    visible: page.loaded && !!page.a.oid
                    spacing: Kirigami.Units.largeSpacing
                    Row {
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Rating"
                            color: Kirigami.Theme.disabledTextColor
                        }
                        StarRating {
                            anchors.verticalCenter: parent.verticalCenter
                            value: Math.max(0, Number(page.a.profileRating) || 0)
                            onRated: stars => Roon.muse("albumRating", stars > 0 ? { oid: page.a.oid, stars: stars } : { oid: page.a.oid, clear: true })
                        }
                    }
                    Controls.ToolButton {
                        id: pickButton
                        icon.name: page.a.isPick ? "starred-symbolic" : "non-starred-symbolic"
                        text: "Pick"
                        checkable: true
                        checked: !!page.a.isPick
                        onClicked: Roon.muse("albumPick", { oid: page.a.oid, on: !page.a.isPick })
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: page.a.isPick ? "Picked: click to go back to what Roon's metadata says" : "Mark this album as a Pick"
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                    Controls.Label {
                        visible: !!page.a.hidden
                        text: page.a.isDuplicate ? "Hidden duplicate" : "Hidden"
                        color: Kirigami.Theme.neutralTextColor
                    }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.metaLine
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
            }
        }

        EditorialCard {
            Layout.fillWidth: true
            texts: page.a.reviews || []
            facts: [{ label: "Length", value: page.a.lengthSeconds ? Ui.lengthText(page.a.lengthSeconds) : "" },
                    { label: "Format", value: page.a.formatLong || page.a.formatName || page.a.formatString || "" },
                    { label: "Dynamic range", value: page.a.dynamicRange || "" },
                    { label: "Added", value: page.a.added || "" },
                    { label: "Label", value: page.a.label || "" }]
        }

        PageTabs {
            Layout.fillWidth: true
            currentId: page.tab
            tabs: [
                { id: "tracks", label: "Tracks" },
                { id: "credits", label: "Credits" },
                { id: "versions", label: "Other versions", visible: page.versions.length > 0 }
            ]
            onSelected: id => page.selectTab(id)
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !page.loaded || (page.tab === "tracks" && page.tracks.length === 0)
            running: visible
        }

        // ---------------------------------------------------------------- Tracks
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.tab === "tracks"
            spacing: 0

            // Roon's selection bar once Select (or Ctrl+click) starts it: Play, ⋯, Edit and Delete for the one ticked track.
            SelectionBar {
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: page.selectMode
                count: page.selCount
                onCleared: page.endSelect()
                onSelectAll: page.selectAll()
                onPlayClicked: root.selectionAct("play", "track", page.selectedTrack())
                onMoreClicked: anchor => root.selectionAct("more", "track", page.selectedTrack(), anchor, "albumTrack")
                onEditClicked: root.selectionAct("edit", "track", page.selectedTrack())
                onDeleteClicked: root.selectionAct("delete", "track", page.selectedTrack())
            }
            // Roon's track toolbar: Focus (credits), All discs, the heart, Filter.
            Flow {
                Layout.fillWidth: true
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: page.tracks.length > 1 && !page.selectMode
                spacing: Kirigami.Units.smallSpacing
                Controls.ToolButton {
                    icon.name: "edit-select-all"
                    text: "Select"
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: "Select tracks (or Ctrl+click)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: page.selectMode = true
                }
                Controls.ToolButton {
                    id: focusBtn
                    visible: page.credits.length > 0
                    icon.name: "arrow-right"
                    text: "Focus"
                    down: focusMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: focusMenu.popup(focusBtn, 0, focusBtn.height)
                    SheetMenu {
                        id: focusMenu
                        Controls.MenuItem { text: "All tracks"; checkable: true; checked: !page.creditFilter; onTriggered: page.creditFilter = null }
                        Controls.MenuSeparator {}
                        Repeater {
                            model: page.credits
                            delegate: Controls.MenuItem {
                                required property var modelData
                                text: (modelData.name || "") + (modelData.role ? " · " + modelData.role : "")
                                checkable: true
                                checked: !!page.creditFilter && page.creditFilter.name === modelData.name
                                onTriggered: page.creditFilter = { name: modelData.name, tracks: (modelData.tracks || []).map(String) }
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    id: discBtn
                    visible: page.discCount > 1
                    icon.name: "media-optical-audio"
                    text: page.discFilter === 0 ? "All discs" : "Disc " + page.discFilter
                    down: discMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: discMenu.popup(discBtn, 0, discBtn.height)
                    SheetMenu {
                        id: discMenu
                        Controls.MenuItem { text: "All discs"; checkable: true; checked: page.discFilter === 0; onTriggered: page.discFilter = 0 }
                        Repeater {
                            model: page.discCount
                            delegate: Controls.MenuItem {
                                required property int index
                                text: "Disc " + (index + 1)
                                checkable: true
                                checked: page.discFilter === index + 1
                                onTriggered: page.discFilter = index + 1
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    icon.name: page.heartOnly ? "emblem-favorite" : "emblem-favorite-symbolic"
                    icon.color: page.heartOnly ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    text: "Favorites only"
                    display: Controls.AbstractButton.IconOnly
                    checkable: true
                    checked: page.heartOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: page.heartOnly = !page.heartOnly
                }
                Kirigami.SearchField {
                    width: Kirigami.Units.gridUnit * (page.narrow ? 9 : 12)
                    placeholderText: "Filter"
                    text: page.trackFilter
                    onTextEdited: page.trackFilter = text
                }
            }
            Kirigami.Chip {
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: !!page.creditFilter
                text: page.creditFilter ? "Credited: " + page.creditFilter.name : ""
                closable: true
                onRemoved: page.creditFilter = null
            }
            Repeater {
                model: page.shownTracks
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property var track: modelData.t
                    readonly property int disc: Number(track.disc) || 1
                    readonly property bool startsDisc: !!page.a.multiDisc
                        && (index === 0 || (Number(page.shownTracks[index - 1].t.disc) || 1) !== disc)
                    readonly property var discMeta: (page.a.discHeaders || {})[String(disc)] || ({})
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.largeSpacing
                        Layout.bottomMargin: Kirigami.Units.smallSpacing
                        visible: entry.startsDisc
                        spacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Kirigami.Heading {
                                Layout.fillWidth: true
                                level: 3
                                text: "Disc " + entry.disc + (entry.discMeta.title ? ": " + entry.discMeta.title : "")
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: !!entry.discMeta.tracks
                                text: Ui.plural(entry.discMeta.tracks || 0, "track")
                                      + (entry.discMeta.lengthSeconds ? " · " + Ui.formatTime(entry.discMeta.lengthSeconds) : "")
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        Controls.Button {
                            icon.name: "media-playback-start"
                            text: "Play disc"
                            onClicked: Roon.playAlbumDisc(entry.disc, "now")
                        }
                    }
                    TrackRow {
                        Layout.fillWidth: true
                        track: entry.track
                        albumArtists: page.a.artists || []
                        showNumber: !!Roon.showTrackNumbers
                        multiDisc: !!page.a.multiDisc
                        showFormat: !!page.a.mixedFormats
                        context: "albumTrack"
                        menuHint: ({ subtitle: page.a.artist || "", image: page.a.image || "", albumKey: page.a.key || "" })
                        selectable: true
                        selectMode: page.selectMode
                        picked: !!page.selected[String(entry.track.oid || "")]
                        onActivated: page.selectMode ? page.toggleSel(entry.track.oid) : Roon.playAlbumTrack(entry.modelData.i, "from")
                        onCtrlActivated: { page.selectMode = true; page.toggleSel(entry.track.oid); }
                    }
                    Kirigami.Separator {
                        Layout.fillWidth: true
                        opacity: 0.4
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.largeSpacing
                visible: !!page.creditFilter && page.shownTracks.length === 0
                text: "No tracks credit this person."
                color: Kirigami.Theme.disabledTextColor
                horizontalAlignment: Text.AlignHCenter
            }
        }

        // ---------------------------------------------------------------- Credits
        Flow {
            id: creditFlow
            Layout.fillWidth: true
            visible: page.tab === "credits" && page.credits.length > 0
            spacing: Kirigami.Units.largeSpacing
            readonly property int columns: Math.max(2, Math.floor((width + spacing) / (Kirigami.Units.gridUnit * 9 + spacing)))
            readonly property real tile: Math.floor((width - spacing * (columns - 1)) / columns)
            Repeater {
                model: page.credits
                delegate: Controls.ItemDelegate {
                    id: person
                    required property var modelData
                    width: creditFlow.tile
                    padding: Kirigami.Units.smallSpacing
                    onPressed: creditMenu.consumed = false
                    onClicked: if (!creditMenu.consumed) Router.go("artist", modelData.key)
                    // Right click / long press: the person's menu (credited tiles carry the PerformerLite oid).
                    ContextTrigger {
                        id: creditMenu
                        menuKind: "artist"
                        menuOid: person.modelData.oid || ""
                        menuHint: ({ title: person.modelData.name || "", image: person.modelData.image || "" })
                    }
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing
                        PersonAvatar {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: Math.min(person.width - Kirigami.Units.largeSpacing * 2, Kirigami.Units.gridUnit * 8)
                            Layout.preferredHeight: Layout.preferredWidth
                            name: person.modelData.name || ""
                            imageKey: person.modelData.image || ""
                            requestSize: 300
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: person.modelData.name || ""
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            Layout.preferredHeight: roleMetrics.height * 2
                            text: person.modelData.role || ""
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignTop
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            FontMetrics { id: roleMetrics; font: Ui.smallFont }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: Ui.plural(person.modelData.trackCount || 0, "track")
                            horizontalAlignment: Text.AlignHCenter
                            color: Kirigami.Theme.linkColor
                            font.underline: trackLink.containsMouse
                            MouseArea {
                                id: trackLink
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.showCreditedTracks(person.modelData)
                            }
                        }
                    }
                }
            }
        }
        EmptyState {
            Layout.fillWidth: true
            visible: page.tab === "credits" && page.credits.length === 0
            iconName: "group"
            text: Roon.album.credited === undefined ? "Loading the credits…" : "Roon has no credits for this album."
        }

        // ---------------------------------------------------------------- Versions
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.tab === "versions"
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: "Groups multiple versions of the same album so they appear as a single cover. You can still open every version from here."
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
            Controls.Button {
                visible: page.versionSel.length > 1
                icon.name: "merge"
                text: "Group selected versions"
                onClicked: { Roon.muse("versionsGroup", { oids: page.versionSel }); page.versionSel = []; }
            }
            Controls.Label {
                visible: page.versions.length === 0
                text: "No other versions."
                color: Kirigami.Theme.disabledTextColor
            }
            Repeater {
                model: [{ label: "In your library", lib: true }, { label: "Streaming", lib: false }]
                delegate: ColumnLayout {
                    id: group
                    required property var modelData
                    readonly property var rows: page.versions.filter(v => !!v.library === modelData.lib)
                    Layout.fillWidth: true
                    visible: rows.length > 0
                    spacing: 0
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        Layout.bottomMargin: Kirigami.Units.smallSpacing
                        level: 3
                        text: group.modelData.label + " · " + group.rows.length
                        elide: Text.ElideRight
                    }
                    Repeater {
                        model: group.rows
                        delegate: Controls.ItemDelegate {
                            id: ver
                            required property var modelData
                            Layout.fillWidth: true
                            highlighted: !!modelData.current
                            onClicked: if (!modelData.current) Router.go("album", modelData.key)
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Controls.CheckBox {
                                    visible: !!ver.modelData.library && !!ver.modelData.oid
                                    checked: page.versionSel.indexOf(String(ver.modelData.oid)) >= 0
                                    onToggled: {
                                        const o = String(ver.modelData.oid), l = page.versionSel.filter(x => x !== o);
                                        page.versionSel = checked ? l.concat([o]) : l;
                                    }
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: "Select to group"
                                }
                                CoverImage {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                                    Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                                    imageKey: ver.modelData.image || ""
                                    requestSize: 120
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label { Layout.fillWidth: true; text: ver.modelData.title || ""; elide: Text.ElideRight }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: ver.modelData.artist || ""
                                        elide: Text.ElideRight
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                }
                                ColumnLayout {
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 0
                                    Controls.Label {
                                        Layout.alignment: Qt.AlignRight
                                        visible: !!ver.modelData.primary
                                        text: "Primary version"
                                        color: Kirigami.Theme.positiveTextColor
                                        font: Ui.smallFont
                                    }
                                    Controls.Label {
                                        Layout.alignment: Qt.AlignRight
                                        text: ver.modelData.current ? "Currently viewing" : (ver.modelData.tracks ? Ui.plural(ver.modelData.tracks, "track") : "")
                                        color: ver.modelData.current ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                                        font: Ui.smallFont
                                    }
                                    Controls.Label {
                                        Layout.alignment: Qt.AlignRight
                                        Layout.maximumWidth: Kirigami.Units.gridUnit * (page.narrow ? 8 : 14)
                                        text: ver.modelData.format || ""
                                        elide: Text.ElideRight
                                        color: Kirigami.Theme.disabledTextColor
                                        font: Ui.smallFont
                                    }
                                }
                                Controls.ToolButton {
                                    id: verMore
                                    visible: !!ver.modelData.library && !!ver.modelData.grouped && !!ver.modelData.oid
                                    icon.name: "overflow-menu"
                                    text: "More"
                                    display: Controls.AbstractButton.IconOnly
                                    onClicked: verMenu.popup(verMore, verMore.width - verMenu.width, verMore.height)
                                    SheetMenu {
                                        id: verMenu
                                        Controls.MenuItem {
                                            text: "Make primary"
                                            icon.name: "starred-symbolic"
                                            enabled: !ver.modelData.primary
                                            onTriggered: Roon.muse("versionsMakePrimary", { oid: ver.modelData.oid })
                                        }
                                        Controls.MenuItem {
                                            text: "Remove from group"
                                            icon.name: "list-remove"
                                            onTriggered: Roon.muse("versionsRemove", { oid: ver.modelData.oid })
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- Shelves under the list
        component AlbumShelf: Shelf {
            id: shelf
            property var rows: []
            Layout.fillWidth: true
            model: rows
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
            delegate: AlbumCell {
                required property var modelData
                width: shelf.itemWidth
                height: shelf.itemHeight
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.artist || ""
                detail: modelData.format || ""
                compilation: !!modelData.compilation
                rating: modelData.rating === undefined ? -1 : modelData.rating
                isPick: !!modelData.isPick
                playable: true
                menuKind: "album"
                menuOid: modelData.oid || ""
                menuKey: modelData.key
                onClicked: Router.go("album", modelData.key)
                onPlayClicked: Roon.playAlbum(modelData.key, "now")
            }
        }
        AlbumShelf {
            title: "More from " + (page.a.artist || "this artist") + " in your library"
            rows: (page.a.moreFromArtist || []).filter(x => x.key !== page.a.key)
        }
        AlbumShelf { title: "Recommended for you"; rows: page.a.recommended || [] }
        AlbumShelf { title: "Similar albums"; rows: page.a.similar || [] }
    }
}
