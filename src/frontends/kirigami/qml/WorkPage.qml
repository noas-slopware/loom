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
    // While the global holds another composition (Back to this page from another one), the page keeps what it showed: emptied,
    // it was built again from nothing when its own composition came back, a full refresh of the page on every Back.
    property var kept: ({})
    readonly property var w: current ? (Roon.work || ({})) : kept
    // Only this page's own item: a page just made is `current` for a moment (before its navArgs arrive) while the
    // global still holds the previous item.
    onWChanged: if (current && navArgs && navArgs.key && String(w.key || "") === String(navArgs.key)) kept = w
    readonly property var view: w.view || ({})
    readonly property bool albumsView: view.view === "albums"
    readonly property bool loaded: !!w.title
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 40
    readonly property var rows: w.rows || []
    readonly property bool hasPerformed: rows.some(r => !!performedText(r))
    // Roon's recording row (work_detail.open_performance.performance): "Performed at" / "Performed" with the place and date.
    function performedText(r) { return r.performedText || r.performed || ""; }
    // "Conducted by", "Featuring" and "Composed by" lines (loomd sends them on the recording row; Roon shows "Composed by"
    // only when the composers differ from the work's).
    function creditLines(r) {
        const out = [];
        if (r.conductedBy) out.push("Conducted by " + r.conductedBy);
        if (r.featuring) out.push("Featuring " + r.featuring);
        const names = (w.composers || []).map(c => c.name || c.title || "").filter(n => n !== "");
        if (r.composedBy && !(names.length > 0 && names.every(n => String(r.composedBy).indexOf(n) >= 0)))
            out.push("Composed by " + r.composedBy);
        return out;
    }

    title: w.title || "Composition"
    // Roon's pinned title bar line (DT-130): the name slides in once the header has scrolled away; a click glides to the top.
    titleDelegate: Component { PinnedTitle { flickable: page.flickable; title: page.w.title || "" } }

    function reload() {
        if (navArgs && navArgs.key)
            Roon.openWork(String(navArgs.key));
    }

    // work_status (DT-88): Roon's own words come from loomd (statusText); "Loaded" has none.
    readonly property string status: String(w.status || "")
    readonly property bool failed: status !== "" && status !== "Loaded" && status !== "InProgress"
    readonly property string stateText: w.statusText || (page.current ? "Loading composition..." : "")
    // Roon's "N recordings" link jumps to the recordings (or albums) row.
    function scrollToRecordings() {
        if (!flickable)
            return;
        const y = recsHeading.mapToItem(flickable.contentItem, 0, 0).y;
        scrollAnim.stop();
        scrollAnim.from = flickable.contentY;
        scrollAnim.to = Math.max(flickable.originY, y - Kirigami.Units.gridUnit);
        scrollAnim.start();
    }
    NumberAnimation { id: scrollAnim; target: page.flickable; property: "contentY"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
    function copyTitle() {
        clip.text = page.w.title || "";
        clip.selectAll();
        clip.copy();
        if (Router.window)
            Router.window.showPassiveNotification("Copied to clipboard");
    }
    // A person of a strip: the artist at the Discography, filtered to this work when loomd gives the work's oid.
    function openPerson(p) {
        if (!p || !p.key)
            return;
        const it = Router.window.openArtist(String(p.key));
        if (it && it.selectTab)
            it.selectTab("discography");
        if (page.w.oid)
            Roon.muse("artistRecordingsView", { view: { focus: [{ column: "works", id: String(page.w.oid), text: page.w.title || "", exclude: false }], complete: true } });
    }
    // The composer's Compositions tab with this work's form (work_more_form "view all").
    function openMoreForm() {
        const c = (w.composers || [])[0];
        if (!c || !c.key)
            return;
        const it = Router.window.openArtist(String(c.key));
        if (it && it.selectTab)
            it.selectTab("compositions");
        const form = (w.moreForm || ({})).form;
        if (form)
            Roon.muse("artistWorksView", { view: { focus: [{ column: "form", id: String(form), text: String(form), exclude: false }] } });
    }
    // Screenshot hooks ("work@shotFocus", "work@shotMore@instrumentation", "work@shotRemoveTag").
    function shotFocus() { workFocus.open = true; focusScroll.restart(); }
    Timer { id: focusScroll; interval: 500; onTriggered: page.scrollToRecordings() }
    function shotMore(id) { workFocus.shotMore(id); }
    function shotFocusApplied() { workFocus.shotApply("performers"); focusScroll.restart(); }
    function shotApply(id) { workFocus.shotApply(id); }
    function shotParts() { partsOpen = true; }
    function shotRemoveTag() { const t = (w.tags || [])[0]; if (t) removeTag.ask(t); }
    function shotRecordings() { scrollToRecordings(); }
    function shotAll() { const p = topConductors; if (p) p.openAll(); }
    property bool partsOpen: false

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

    // One recording's menu (Roon's performance menu): Go to album, Export...; its play actions follow.
    function recordingHint(r) {
        return { context: "workRecording", index: r.index, albumKey: r.albumKey || "", title: r.title || "", subtitle: r.album || "", image: r.image || "" };
    }

    ColumnLayout {
        spacing: Ui.blockGap
        TextEdit { id: clip; visible: false }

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
                visible: page.loaded
                text: page.w.title || ""
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
                // Roon: a long press copies the title.
                TapHandler {
                    acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
                    onLongPressed: page.copyTitle()
                }
                TapHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    acceptedButtons: Qt.RightButton
                    onTapped: page.copyTitle()
                }
            }
            LinkLine {
                Layout.fillWidth: true
                label: "Composed by"
                links: page.w.composers || []
                kind: "artist"
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                color: Kirigami.Theme.textColor
            }
            // work_detail.performances: "1 recording" / "N recordings" scrolls to the recordings.
            LinkText {
                visible: (page.w.recordings || 0) > 0
                text: Ui.plural(page.w.recordings || 0, "recording")
                href: "x"
                routed: false
                baseColor: Kirigami.Theme.linkColor
                onActivated: page.scrollToRecordings()
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: [page.w.period || "", page.w.instrumentation || "", page.w.form || "",
                       page.w.minutes ? Ui.plural(page.w.minutes, "minute") : ""].filter(s => s !== "").join(", ")
            }
            // work_detail.tag_link.tag: chips; a tap opens the tag, the cross asks to remove it from the work.
            Flow {
                Layout.fillWidth: true
                visible: (page.w.tags || []).length > 0
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.w.tags || []
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.name || ""
                        icon.name: "tag"
                        closable: true
                        onClicked: Router.go("tag", modelData.key)
                        onRemoved: removeTag.ask(modelData)
                    }
                }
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
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("work", "", { context: "workPage", header: true, title: page.w.title || "", subtitle: page.w.year || "" })
                }
            }
        }

        // work_status (DT-88): loading, not found, deleted and the errors, in Roon's words.
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !page.loaded && !page.failed
            running: visible
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !page.loaded && page.stateText !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: page.failed ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
            text: page.stateText
        }

        // work_detail.description: the text, its source (chips when expanded) and, under it, who it mentions.
        EditorialCard {
            id: description
            Layout.fillWidth: true
            texts: (page.w.texts || []).length > 0 ? page.w.texts
                   : page.w.blurb ? [{ text: page.w.blurb, source: "Roon", url: "", author: "" }] : []
        }
        LinkLine {
            Layout.fillWidth: true
            visible: links.length > 0
            label: "Mentioned in this description:"
            links: ((description.shown && description.shown.mentions) || []).map(m => ({ key: m.key, name: m.name, kind: m.kind }))
            font: Ui.smallFont
        }

        // The work's Parts (Work.Parts): section titles, part title, role and first line; five until expanded.
        ColumnLayout {
            id: parts
            readonly property var all: page.w.parts || []
            readonly property var shown: page.partsOpen ? all : all.slice(0, 5)
            Layout.fillWidth: true
            visible: all.length > 0
            spacing: 0
            Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Parts"; Layout.bottomMargin: Kirigami.Units.smallSpacing }
            Repeater {
                model: parts.shown
                delegate: ColumnLayout {
                    id: part
                    required property var modelData
                    required property int index
                    readonly property bool newSection: !!modelData.section && (index === 0 || parts.shown[index - 1].section !== modelData.section)
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        visible: part.newSection
                        Layout.fillWidth: true
                        Layout.topMargin: index === 0 ? 0 : Kirigami.Units.largeSpacing
                        text: part.modelData.section || ""
                        color: Kirigami.Theme.disabledTextColor
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        spacing: Kirigami.Units.largeSpacing
                        Controls.Label {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 1.6
                            Layout.alignment: Qt.AlignTop
                            horizontalAlignment: Text.AlignRight
                            text: part.modelData.sequence > 0 ? part.modelData.sequence : ""
                            color: Kirigami.Theme.disabledTextColor
                            font.features: { "tnum": 1 }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: (part.modelData.title || "") + (part.modelData.alternate ? " (alternate)" : "")
                                wrapMode: Text.Wrap
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: [part.modelData.role || "", part.modelData.firstLine || ""].filter(s => s !== "").join(" · ")
                                wrapMode: Text.Wrap
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                    }
                }
            }
            Controls.Button {
                visible: parts.all.length > 5
                Layout.topMargin: Kirigami.Units.smallSpacing
                flat: true
                text: page.partsOpen ? "Show fewer parts" : "Show all " + parts.all.length + " parts"
                icon.name: page.partsOpen ? "arrow-up" : "arrow-down"
                onClicked: page.partsOpen = !page.partsOpen
            }
        }

        WorkPeople {
            Layout.fillWidth: true
            title: "Top performers"
            rows: page.w.topPerformers || []
            onPicked: person => page.openPerson(person)
        }
        WorkPeople {
            id: topConductors
            Layout.fillWidth: true
            title: "Top conductors"
            rows: page.w.topConductors || []
            onPicked: person => page.openPerson(person)
        }
        WorkPeople {
            Layout.fillWidth: true
            title: "Top ensembles"
            rows: page.w.topEnsembles || []
            onPicked: person => page.openPerson(person)
        }

        Shelf {
            id: popular
            readonly property var more: page.w.moreForm || ({})
            readonly property string composer: (page.w.composers || []).length > 0 ? page.w.composers[0].name : ""
            Layout.fillWidth: true
            title: more.form ? "Popular " + page.plural(more.form) + (composer ? " by " + composer : "") : "More by " + composer
            showMore: !!more.form && !!composer
            moreText: "View all"
            onMore: page.openMoreForm()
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
            id: recsHeading
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            level: 2
            text: page.albumsView ? "All albums" : "All recordings"
            visible: page.loaded
        }
        // The Focus panel of the recordings (or albums) browser: Format, Source, Performers, Conductors, Ensembles,
        // Producers, Genre, Label, Composers (workdetails.broo focus_work_details_*_defaults).
        WorkFocus {
            id: workFocus
            Layout.fillWidth: true
            visible: page.loaded && (page.w.focus || []).length > 0
            columns: page.w.focus || []
            view: page.view
            onChangeRequested: delta => page.change(delta)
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
                autoAccept: false   // Enter applies now, typing waits for the timer (autoAccept sent every change twice)
                onTextEdited: filterTimer.restart()
                onAccepted: { filterTimer.stop(); page.change({ text: text }); }
                // work_detail.performances_filter / albums_filter: the "/" key.
                Shortcut { sequence: "/"; enabled: page.isCurrentPage && !filter.activeFocus; onActivated: filter.forceActiveFocus() }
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
                        topPadding: Ui.rowPadding
                        bottomPadding: Ui.rowPadding
                        highlighted: entry.playing
                        onPressed: hold.consumed = false
                        onClicked: if (!hold.consumed) Roon.playRecording(entry.modelData.index, "now")
                        // Right click / long press: the recording's menu, at the pointer.
                        ContextTrigger {
                            id: hold
                            menuKind: "performance"
                            menuOid: entry.modelData.oid || ""
                            menuHint: page.recordingHint(entry.modelData)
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
                                    label: "Appears on"
                                    visible: !!entry.modelData.albumKey
                                    links: entry.modelData.albumKey ? [{ key: entry.modelData.albumKey, name: entry.modelData.album || "" }] : []
                                    kind: "album"
                                    font: Ui.smallFont
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                                Repeater {
                                    model: page.creditLines(entry.modelData)
                                    delegate: Controls.Label {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: Kirigami.Theme.disabledTextColor
                                        font: Ui.smallFont
                                        elide: Text.ElideRight
                                    }
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: !!page.performedText(entry.modelData)
                                    text: (entry.modelData.performedLabel || "Performed") + " " + page.performedText(entry.modelData)
                                    elide: Text.ElideRight
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                            // wide: Roon's columns
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 4
                                visible: !page.narrow
                                spacing: Ui.textGap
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
                                spacing: Ui.textGap
                                Controls.Label { text: "Performed by"; font.capitalization: Font.AllUppercase; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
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
                                // The artist recording row's other credits (`conductedBy`, `featuring`, `composedBy`).
                                Repeater {
                                    model: page.creditLines(entry.modelData)
                                    delegate: Controls.Label {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: Kirigami.Theme.disabledTextColor
                                        font: Ui.smallFont
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                            ColumnLayout {
                                Layout.alignment: Qt.AlignTop
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.horizontalStretchFactor: 4
                                visible: !page.narrow
                                spacing: Ui.textGap
                                Controls.Label { text: "Appears on"; font.capitalization: Font.AllUppercase; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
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
                                spacing: Ui.textGap
                                Controls.Label { text: entry.modelData.performedLabel || "Performed"; font.capitalization: Font.AllUppercase; color: Kirigami.Theme.disabledTextColor; font.pointSize: Ui.smallFont.pointSize; font.letterSpacing: 0.5 }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: page.performedText(entry.modelData)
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
                                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                    Controls.ToolTip.text: text
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    enabled: !!entry.modelData.oid
                                    onClicked: Router.window.openContextMenu("performance", entry.modelData.oid || "", page.recordingHint(entry.modelData), more)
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
            visible: page.loaded && !!page.w.loading
            running: visible
        }
        // Nothing narrows the list and still nothing: Roon's missing-content text.
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.loaded && !page.w.loading && page.w.total === 0
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: page.albumsView ? (page.narrowedView ? "No albums match." : "Albums unavailable") : (page.narrowedView ? "No recordings match." : "Recordings unavailable")
                font.weight: page.narrowedView ? Font.Normal : Font.DemiBold
                color: page.narrowedView ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !page.narrowedView
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: "Make sure your storage device is connected or check your internet connection and streaming services settings."
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }

    // popup_remove_tag (workdetails.broo:1294): a one-entry menu on the tag chip, "Remove tag" (tag.menu_item), takes the work out of the tag.
    Controls.Menu {
        id: removeTag
        property var tag: ({})
        function ask(t) { tag = t; popup(); }
        Controls.MenuItem {
            text: "Remove tag"
            icon.name: "list-remove"
            onTriggered: {
                Roon.loadTagsFor("work");
                Roon.muse("tagItem", { tag: String(removeTag.tag.oid || ""), on: false });
            }
        }
    }
    readonly property bool narrowedView: !!view.library || !!view.favorites || (view.text || "") !== "" || (view.focus || []).length > 0
}
