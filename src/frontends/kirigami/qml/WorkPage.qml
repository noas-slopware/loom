import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Composition page, Roon's: year, title, "Composed by", the recording count and the work's facts,
// Play now split, heart, ⋮; the description; Top performers; "Popular <form>s by <composer>"; then
// All recordings with Roon's controls (Library and heart filters, VIEW Recordings | Albums, SORT BY,
// Only complete recordings, Filter), loaded in windows as the page scrolls.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})

    readonly property bool current: !navArgs || !navArgs.key || String(Roon.work.key || "") === String(navArgs.key)
    readonly property var w: current ? (Roon.work || ({})) : ({})
    readonly property var view: w.view || ({})
    readonly property bool albumsView: view.view === "albums"
    readonly property bool loaded: !!w.title
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 40
    readonly property var rows: w.rows || []
    readonly property bool hasPerformed: rows.some(r => !!r.performed)

    title: w.title || "Composition"

    function reload() {
        if (navArgs && navArgs.key)
            Roon.openWork(String(navArgs.key));
    }

    // Roon's orderings (Core TrackOrderingFactory / AlbumOrderingFactory) and their default directions.
    readonly property var recordingSorts: [{ text: "Recording date", value: "Date", asc: false }, { text: "Release date", value: "ReleaseDate", asc: false },
                                          { text: "Popularity", value: "Popularity", asc: false }, { text: "Album", value: "AlbumTitle", asc: true }]
    readonly property var albumSorts: [{ text: "Date", value: "ReleaseDate", asc: false }, { text: "Popularity", value: "Popularity", asc: false },
                                       { text: "Title", value: "Title", asc: true }]
    readonly property var sorts: albumsView ? albumSorts : recordingSorts
    readonly property var currentSort: sorts.find(s => s.value === view.ordering) || sorts.find(s => s.value === "Popularity")
    readonly property bool ascending: view.ascending === undefined || view.ascending === null ? currentSort.asc : !!view.ascending

    function change(delta) {
        const v = Object.assign({}, view);
        for (const k in delta) {
            if (delta[k] === undefined)
                delete v[k];
            else
                v[k] = delta[k];
        }
        Roon.setWorkView(v);
    }
    function plural(form) {
        if (/[^aeiou]y$/i.test(form)) return form.slice(0, -1) + "ies";
        if (/(s|x|ch|sh)$/i.test(form)) return form + "es";
        return form + "s";
    }
    function maybeMore() {
        if (w.more && !w.loading && flickable && flickable.contentY + flickable.height > flickable.contentHeight - 800)
            Roon.moreWork();
    }
    Connections {
        target: page.flickable
        function onContentYChanged() { page.maybeMore(); }
        function onContentHeightChanged() { page.maybeMore(); }
    }

    // One recording's ⋮ (Roon's): play it, its track menu, the album, each performer.
    Controls.Menu {
        id: recMenu
        property var row: ({})
        Controls.MenuItem { text: "Play now"; icon.name: "media-playback-start"; onTriggered: Roon.playRecording(recMenu.row.index, "now") }
        Controls.MenuItem { text: "Add next"; icon.name: "media-skip-forward"; onTriggered: Roon.playRecording(recMenu.row.index, "next") }
        Controls.MenuItem { text: "Queue"; icon.name: "list-add"; onTriggered: Roon.playRecording(recMenu.row.index, "queue") }
        Controls.MenuSeparator {}
        Controls.MenuItem {
            text: "Track menu…"
            icon.name: "overflow-menu"
            onTriggered: Router.window.openContextMenu("track", recMenu.row.oid || "", { title: recMenu.row.title || "", subtitle: recMenu.row.album || "", image: recMenu.row.image || "" })
        }
        Controls.MenuItem {
            visible: !!recMenu.row.albumKey
            height: visible ? implicitHeight : 0
            text: "Go to " + (recMenu.row.album || "album")
            icon.name: "media-optical-audio"
            onTriggered: Router.go("album", recMenu.row.albumKey)
        }
        Repeater {
            model: recMenu.row.performerLinks || []
            delegate: Controls.MenuItem {
                required property var modelData
                text: "Go to " + modelData.name
                icon.name: "user"
                onTriggered: Router.go("artist", modelData.key)
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5

        // ------------------------------------------------------------ header
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: page.w.year || ""
                color: Kirigami.Theme.disabledTextColor
                font.weight: Font.DemiBold
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                text: page.loaded ? page.w.title : (page.w.error || (page.current ? "Loading the composition…" : ""))
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
            LinkLine {
                Layout.fillWidth: true
                label: "Composed by"
                links: page.w.composers || []
                kind: "artist"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                color: Kirigami.Theme.textColor
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: (page.w.recordings || 0) > 0
                text: Ui.plural(page.w.recordings || 0, "recording")
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: [page.w.period || "", page.w.instrumentation || "", page.w.form || "",
                       page.w.minutes ? Ui.plural(page.w.minutes, "minute") : ""].filter(s => s !== "").join(", ")
            }
            Flow {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: page.loaded
                spacing: Kirigami.Units.smallSpacing
                PlaySplitButton {
                    kind: "work"
                    onPlay: how => Roon.playWork(how)
                }
                HeroHeart {
                    on: !!page.w.favorite
                    onClicked: Roon.itemAction("work", "", on ? "unfavorite" : "favorite")
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("work", "", { title: page.w.title || "", subtitle: page.w.year || "" })
                }
            }
        }

        EditorialCard {
            Layout.fillWidth: true
            texts: (page.w.texts || []).length > 0 ? page.w.texts
                   : page.w.blurb ? [{ text: page.w.blurb, source: "Roon", url: "", author: "" }] : []
        }

        PeopleCarousel {
            Layout.fillWidth: true
            title: "Top performers"
            rows: page.w.topPerformers || []
            subtitleLines: 1
        }

        Shelf {
            id: popular
            readonly property var more: page.w.moreForm || ({})
            readonly property string composer: (page.w.composers || []).length > 0 ? page.w.composers[0].name : ""
            Layout.fillWidth: true
            title: more.form ? "Popular " + page.plural(more.form) + (composer ? " by " + composer : "") : "More by " + composer
            itemWidth: Math.min(Kirigami.Units.gridUnit * 18, Math.max(Kirigami.Units.gridUnit * 12, (width - Kirigami.Units.largeSpacing) / 2))
            itemHeight: Kirigami.Units.gridUnit * 6.5
            model: more.works || []
            delegate: CompositionCard {
                required property var modelData
                width: popular.itemWidth
                height: popular.itemHeight
                work: modelData
                detailed: true
            }
        }

        // ------------------------------------------------------------ All recordings
        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            level: 2
            text: "All recordings"
            visible: page.loaded
        }
        Flow {
            Layout.fillWidth: true
            visible: page.loaded
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Chip {
                text: "Library"
                icon.name: "folder-music"
                closable: false
                checkable: true
                checked: !!page.view.library
                onToggled: page.change({ library: checked })
            }
            Kirigami.Chip {
                text: "Favorites"
                icon.name: "emblem-favorite-symbolic"
                closable: false
                checkable: true
                checked: !!page.view.favorites
                onToggled: page.change({ favorites: checked })
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: page.loaded
            spacing: Kirigami.Units.smallSpacing
            Kirigami.SearchField {
                id: filter
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                placeholderText: "Filter"
                text: page.view.text || ""
                onTextEdited: filterTimer.restart()
                onAccepted: { filterTimer.stop(); page.change({ text: text }); }
                Timer {
                    id: filterTimer
                    interval: 300
                    onTriggered: page.change({ text: filter.text })
                }
            }
            Item { Layout.fillWidth: true }
            OptionsMenuButton {
                text: (page.albumsView ? "Albums" : "Recordings") + " by " + page.currentSort.text.toLowerCase()
                showDirection: true
                ascending: page.ascending
                sections: [
                    { id: "view", title: "VIEW", options: [{ text: "Albums", value: "albums", selected: page.albumsView },
                                                           { text: "Recordings", value: "recordings", selected: !page.albumsView }] },
                    { id: "sort", title: "SORT BY", options: page.sorts.map(s => ({
                        text: s.text, value: s.value, selected: s.value === page.currentSort.value,
                        ascending: s.value === page.currentSort.value ? page.ascending : undefined })) }
                ]
                toggles: page.albumsView ? [] : [{ text: "Only complete recordings", value: "complete", checked: page.view.complete !== false }]
                onChosen: (section, value) => {
                    if (section === "view") {
                        if ((value === "albums") === page.albumsView)
                            return;
                        const other = value === "albums" ? page.albumSorts : page.recordingSorts;
                        page.change({ view: value, ordering: other.some(s => s.value === page.view.ordering) ? page.view.ordering : "Popularity", ascending: undefined });
                    } else if (value === page.currentSort.value) {
                        page.change({ ascending: !page.ascending });
                    } else {
                        page.change({ ordering: value, ascending: undefined });
                    }
                }
                onOptionToggled: page.change({ complete: page.view.complete === false })
            }
        }

        // Recordings view: cover, "Released 1984" over the title, PERFORMED BY, APPEARS ON,
        // PERFORMED, length, ⋮. A click plays the recording. On a phone the columns stack.
        ColumnLayout {
            id: recs
            Layout.fillWidth: true
            visible: !page.albumsView
            spacing: 0
            Repeater {
                model: page.albumsView ? [] : page.rows
                delegate: ColumnLayout {
                    id: entry
                    required property var modelData
                    readonly property bool playing: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.ItemDelegate {
                        Layout.fillWidth: true
                        highlighted: entry.playing
                        onPressed: hold.consumed = false
                        onClicked: if (!hold.consumed) Roon.playRecording(entry.modelData.index, "now")
                        // Right click / long press: the recording's own ⋮ menu, at the pointer.
                        ContextTrigger {
                            id: hold
                            menuEnabled: false
                            alwaysConsume: true
                            onRequested: (x, y) => {
                                recMenu.row = entry.modelData;
                                recMenu.popup(hold.parent, x, y);
                            }
                        }
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            CoverImage {
                                Layout.alignment: Qt.AlignTop
                                Layout.preferredWidth: Kirigami.Units.gridUnit * (page.narrow ? 3.2 : 4)
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: entry.modelData.image || ""
                                requestSize: 160
                            }
                            // phone: everything stacked in one column
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignTop
                                visible: page.narrow
                                spacing: 0
                                Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: entry.modelData.released || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: entry.modelData.title || ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    font.weight: Font.DemiBold
                                    color: entry.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                }
                                Controls.Label { Layout.fillWidth: true; visible: entry.modelData.complete === false; text: "Partial recording"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                                LinkLine {
                                    Layout.fillWidth: true
                                    label: "Performed by"
                                    visible: (entry.modelData.performerLinks || []).length > 0
                                    links: entry.modelData.performerLinks || []
                                    kind: "artist"
                                    font: Ui.smallFont
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: (entry.modelData.performerLinks || []).length === 0 && !!entry.modelData.performers
                                    text: "Performed by " + (entry.modelData.performers || "")
                                    elide: Text.ElideRight
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                                LinkLine {
                                    Layout.fillWidth: true
                                    label: "On"
                                    visible: !!entry.modelData.albumKey
                                    links: entry.modelData.albumKey ? [{ key: entry.modelData.albumKey, name: entry.modelData.album || "" }] : []
                                    kind: "album"
                                    font: Ui.smallFont
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }
                            // wide: Roon's columns
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 4
                                visible: !page.narrow
                                spacing: 2
                                Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: entry.modelData.released || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: entry.modelData.title || ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    font.weight: Font.DemiBold
                                    color: entry.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                }
                                Controls.Label { visible: entry.modelData.complete === false; text: "Partial recording"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                            }
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 4
                                visible: !page.narrow
                                spacing: 2
                                Controls.Label { text: "PERFORMED BY"; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
                                LinkLine {
                                    Layout.fillWidth: true
                                    visible: (entry.modelData.performerLinks || []).length > 0
                                    links: entry.modelData.performerLinks || []
                                    kind: "artist"
                                    color: Kirigami.Theme.textColor
                                    maximumLineCount: 3
                                    elide: Text.ElideRight
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: (entry.modelData.performerLinks || []).length === 0
                                    text: entry.modelData.performers || ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 3
                                    elide: Text.ElideRight
                                }
                            }
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 4
                                visible: !page.narrow
                                spacing: 2
                                Controls.Label { text: "APPEARS ON"; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
                                LinkText {
                                    Layout.fillWidth: true
                                    text: entry.modelData.album || ""
                                    href: entry.modelData.albumKey ? Router.href("album", entry.modelData.albumKey) : ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                }
                            }
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 3
                                visible: !page.narrow && page.hasPerformed
                                spacing: 2
                                Controls.Label { text: "PERFORMED"; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: entry.modelData.performed || ""
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 3
                                    elide: Text.ElideRight
                                }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignTop
                                spacing: 0
                                Controls.Label {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3.6
                                    horizontalAlignment: Text.AlignRight
                                    text: Ui.formatTime(entry.modelData.length)
                                    color: Kirigami.Theme.disabledTextColor
                                    font.features: { "tnum": 1 }
                                    rightPadding: Kirigami.Units.smallSpacing
                                }
                                Controls.ToolButton {
                                    id: more
                                    icon.name: "overflow-menu"
                                    text: "More"
                                    display: Controls.AbstractButton.IconOnly
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: text
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    onClicked: {
                                        recMenu.row = entry.modelData;
                                        recMenu.popup(more, more.width - recMenu.implicitWidth, more.height);
                                    }
                                }
                            }
                        }
                    }
                    Kirigami.Separator { Layout.fillWidth: true; opacity: 0.4 }
                }
            }
        }

        // Albums view
        AlbumFlowGrid {
            Layout.fillWidth: true
            visible: page.albumsView
            rows: page.albumsView ? (page.w.albums || []).map(a => Object.assign({}, a, {
                detail: [a.year || "", a.format || ""].filter(s => s !== "").join(" · ") })) : []
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !!page.w.loading || !page.loaded
            running: visible
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: page.loaded && !page.w.loading && page.w.total === 0
            horizontalAlignment: Text.AlignHCenter
            color: Kirigami.Theme.disabledTextColor
            text: page.albumsView ? "No albums match." : "No recordings match."
        }
    }
}
