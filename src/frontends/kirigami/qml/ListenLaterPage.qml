import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Listen Later: what she set aside from an album, track or artist ⋯ menu, newest first. A gradient header with a
// mosaic of covers and the title, a count line with the Filter link and ⋯ More, then the rows: the cover ticks
// the row for Roon's selection bar, the title opens its album or artist, Play, ✕ and ⋯ are the row's buttons.
// Empty: Roon's own sentences.
Kirigami.ScrollablePage {
    id: pg
    title: "Listen Later"
    property var navArgs: ({})
    function reload() { Roon.loadList("listenlater"); }
    // The list's load failed (modelStatus "list:listenlater"): the alert bar shows Roon's page_reload with Reload page.
    readonly property bool loadFailed: !!(Roon.modelStatus && Roon.modelStatus["list:listenlater"] && Roon.modelStatus["list:listenlater"].failed)

    readonly property var rows: Roon.list("listenlater")
    RowSnapshot { id: snap; rows: pg.rows; filter: filterField.text }
    // Roon moves items to a "Played" section after the thresholds in Settings; the rows say so (played).
    readonly property int playedCount: snap.items.filter(r => !!r.played).length
    readonly property bool filtering: filterField.text.trim() !== ""
    // Up to four distinct covers for the header.
    readonly property var mosaic: {
        const out = [];
        for (let i = 0; i < pg.rows.count && out.length < 4; i++) {
            const img = pg.rows.get(i).image || "";
            if (img !== "" && out.indexOf(img) < 0)
                out.push(img);
        }
        return out;
    }
    // "No items", "1 item", "N items"; while filtering "N of 1 item" / "N of M items".
    readonly property string countText: {
        const total = pg.rows.count;
        const noun = total === 1 ? "item" : "items";
        if (filtering)
            return snap.items.length + " of " + total + " " + noun;
        return total === 0 ? "No items" : total + " " + noun;
    }

    function activate(r) {
        switch (r.kind) {
        case "album": root.openAlbum(r.key); break;
        case "artist": root.openArtist(r.key); break;
        default: Roon.activateRow(r); break;
        }
    }
    function playRow(r) {
        if (r.kind === "album") Roon.playAlbum(r.key, "now");
        else if (r.kind === "track") Roon.trackAction(r.oid, "now");
        else Roon.muse("playSelection", { kind: "artist", oids: [r.oid], how: "now" });
    }

    // The "/" key and the Filter link open the filter field.
    property bool filterOpen: false
    function activateFilter() { filterOpen = true; filterField.forceActiveFocus(); }

    // Roon's selection: the row covers toggle it, one kind at a time (album, track or artist); no Select all.
    property string selKind: "album"
    property int pickSeq: 0
    SelectionState { id: selState; onActiveChanged: if (!active) pg.selKind = "album" }
    readonly property bool selectionActive: selState.active
    function pick(r) {
        const kind = r.kind === "artist" ? "artist" : r.kind === "album" ? "album" : "track";
        if (!r.oid)
            return;
        if (selState.has && selKind !== kind)
            selState.selectNone();
        selKind = kind;
        selState.toggle(r.oid, ++pickSeq, "", kind === "album" ? (r.key || "") : "");
    }
    function shotBar(n) {
        selState.active = true;
        for (let i = 0; i < (Number(n) || 1) && i < snap.items.length; i++)
            pg.pick(snap.items[i]);
    }
    function shotFilter(t) { filterOpen = true; filterField.text = t || "z"; }

    property string lastLink: Roon.internalLink
    Component.onCompleted: reload()
    Connections {
        target: Roon
        // Only when the link turns "connected", not on every connection update.
        function onConnectionChanged() {
            const now = Roon.internalLink;
            if (now === pg.lastLink)
                return;
            pg.lastLink = now;
            if (now === "connected")
                pg.reload();
        }
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: ColumnLayout {
            spacing: 0
            SelectionBar {
                Layout.fillWidth: true
                visible: selState.active
                sel: selState
                surface: "listenLater"
                kind: pg.selKind
                dropdown: false
                menuContext: "listenLater"
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !selState.active
                Controls.Label {
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    text: pg.countText
                    color: Kirigami.Theme.disabledTextColor
                }
                Item { Layout.fillWidth: true }
                Controls.ToolButton {
                    visible: pg.playedCount > 0
                    icon.name: "go-down"
                    text: "Jump to played items"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: {
                        const i = snap.items.findIndex(r => !!r.played);
                        if (i >= 0) list.positionViewAtIndex(i, ListView.Beginning);
                    }
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Kirigami.SearchField {
                    id: filterField
                    visible: pg.filterOpen || text !== ""
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                    placeholderText: "Filter"
                    onVisibleChanged: if (visible) forceActiveFocus()
                }
                Controls.ToolButton {
                    visible: !filterField.visible
                    text: "Filter"
                    icon.name: "view-filter"
                    onClicked: pg.activateFilter()
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Filter (/)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Controls.ToolButton {
                    id: llMore
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: llMenu.popup(llMore, llMore.width - llMenu.implicitWidth, llMore.height)
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    SheetMenu {
                        id: llMenu
                        Controls.MenuItem {
                            text: "Mark all as unplayed"
                            icon.name: "edit-undo"
                            enabled: pg.playedCount > 0
                            onTriggered: Roon.muse("listenLaterMarkAllUnplayed")
                        }
                        Controls.MenuItem {
                            text: "Clear all played"
                            icon.name: "edit-clear-all"
                            enabled: pg.playedCount > 0
                            onTriggered: Roon.muse("listenLaterClearPlayed")
                        }
                    }
                }
            }
        }
    }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        model: snap.items.map(r => Object.assign({}, r, { group: r.played ? "played" : "list" }))
        boundsBehavior: Flickable.StopAtBounds

        // Roon's gradient header: a mosaic of up to four covers and the serif title.
        header: Item {
            id: heroBox
            readonly property real heroHeight: pg.rows.count > 0 || pg.rows.loading ? Kirigami.Units.gridUnit * 7 : 0
            // Everything is played: Roon says so above the played items.
            readonly property bool caughtUp: pg.rows.count > 0 && pg.playedCount === pg.rows.count && !pg.filtering
            width: list.width
            height: heroHeight + (caughtUp ? Kirigami.Units.gridUnit * 9 : 0)
            visible: height > 0
            Kirigami.PlaceholderMessage {
                visible: heroBox.caughtUp
                anchors.horizontalCenter: parent.horizontalCenter
                y: heroBox.heroHeight + Kirigami.Units.largeSpacing
                width: parent.width - Kirigami.Units.gridUnit * 4
                text: "You're all caught up"
                explanation: "Go find more stuff to add to Listen Later"
                icon.name: "chronometer"
            }
            Rectangle {
                width: parent.width
                height: heroBox.heroHeight
                anchors.margins: Kirigami.Units.smallSpacing
                radius: Kirigami.Units.cornerRadius * 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.32) }
                    GradientStop { position: 1.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.04) }
                }
            }
            RowLayout {
                x: Kirigami.Units.gridUnit
                width: parent.width - Kirigami.Units.gridUnit * 2
                height: heroBox.heroHeight
                spacing: Kirigami.Units.gridUnit
                Item {
                    readonly property real cover: heroBox.heroHeight - Kirigami.Units.gridUnit * 1.5
                    Layout.preferredHeight: cover
                    Layout.alignment: Qt.AlignVCenter
                    Layout.preferredWidth: cover + Math.max(0, pg.mosaic.length - 1) * Kirigami.Units.gridUnit * 2.2
                    Repeater {
                        model: pg.mosaic
                        delegate: CoverImage {
                            required property string modelData
                            required property int index
                            x: index * Kirigami.Units.gridUnit * 2.2
                            width: parent.cover
                            height: width
                            imageKey: modelData
                            requestSize: 200
                            shadow: true
                            z: -index
                        }
                    }
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: "Listen Later"
                    elide: Text.ElideRight
                }
            }
        }

        section.property: "group"
        section.criteria: ViewSection.FullString
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            readonly property bool played: section === "played"
            width: ListView.view ? ListView.view.width : 0
            height: played ? implicitHeight : 0
            clip: true
            label: played ? Ui.plural(pg.playedCount, "played item") : ""
            // Roon's "Back to my list".
            Controls.ToolButton {
                visible: !!parent && !!parent.played
                text: "Back to my list"
                icon.name: "go-up"
                onClicked: list.positionViewAtBeginning()
            }
        }
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            readonly property bool picked: selState.isPicked(modelData.oid || "")
            width: ListView.view.width
            highlighted: picked
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active) pg.pick(modelData);
                else pg.activate(modelData);
            }
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; pg.pick(row.modelData); }
            }
            ContextTrigger {
                id: hold
                menuKind: row.modelData.kind === "artist" ? "artist" : row.modelData.kind === "album" ? "album" : "track"
                menuOid: row.modelData.oid || ""
                menuHint: ({ context: "listenLater", listenLaterOid: row.modelData.listenLaterOid || "", title: row.modelData.title, subtitle: row.modelData.subtitle, image: row.modelData.image, round: row.modelData.kind === "artist", albumKey: row.modelData.kind === "album" ? (row.modelData.key || "") : "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                // The cover is the selection toggle.
                Controls.AbstractButton {
                    id: coverBtn
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                    Layout.preferredHeight: Layout.preferredWidth
                    onClicked: pg.pick(row.modelData)
                    Accessible.name: row.picked ? "Deselect" : "Select"
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: row.picked ? "Deselect" : "Select"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    contentItem: Item {
                        PersonAvatar {
                            anchors.fill: parent
                            visible: row.modelData.kind === "artist"
                            name: row.modelData.title || ""
                            imageKey: row.modelData.image || ""
                            requestSize: 120
                        }
                        CoverImage {
                            anchors.fill: parent
                            visible: row.modelData.kind !== "artist"
                            imageKey: row.modelData.image || ""
                            requestSize: 120
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: row.modelData.kind === "artist" ? width / 2 : Kirigami.Units.cornerRadius
                            visible: row.picked || coverBtn.hovered || selState.active
                            color: row.picked ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.55) : Qt.rgba(0, 0, 0, 0.25)
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Kirigami.Units.iconSizes.smallMedium
                                height: width
                                source: row.picked ? "checkbox" : "list-add"
                                color: "white"
                                isMask: true
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.title || ""; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [row.modelData.subtitle, row.modelData.detail].filter(s => !!s).join(" · ")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                // Where the content comes from: TIDAL's mark, or the service's name.
                ServiceMark {
                    visible: row.modelData.source === "tidal"
                    service: "tidal"
                    size: Kirigami.Units.gridUnit
                    color: Kirigami.Theme.disabledTextColor
                    Layout.alignment: Qt.AlignVCenter
                }
                Controls.Label {
                    visible: row.modelData.source === "qobuz" || row.modelData.source === "kkbox"
                    text: row.modelData.source === "qobuz" ? "Qobuz" : "KKBOX"
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
                Controls.Label {
                    visible: !!row.modelData.trailing
                    text: row.modelData.trailing || ""
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
                Controls.ToolButton {
                    icon.name: "media-playback-start"
                    text: "Play now"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: pg.playRow(row.modelData)
                }
                Controls.ToolButton {
                    icon.name: "window-close"
                    text: "Remove from Listen Later"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: {
                        const r = row.modelData;
                        Roon.removeListenLater(r.listenLaterOid || "", r.kind || "", r.oid || "", r.title || "");
                    }
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: {
                        const r = row.modelData;
                        root.openContextMenu(r.kind === "artist" ? "artist" : r.kind === "album" ? "album" : "track", r.oid,
                                             { context: "listenLater", listenLaterOid: r.listenLaterOid || "", title: r.title, subtitle: r.subtitle, image: r.image });
                    }
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            width: Kirigami.Units.gridUnit * 4
            height: width
            visible: pg.rows.count === 0 && pg.rows.loading
            running: visible
        }

        // Nothing at all: Roon's to do list.
        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.rows.count === 0 && !pg.rows.loading
            iconName: "chronometer"
            text: "Your musical to do list"
            hint: "Click the clock button on any album, artist, tracks, or track to add it to your Listen Later"
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.rows.count > 0 && snap.items.length === 0
            text: "Nothing matches “" + filterField.text + "”"
            icon.name: "edit-find"
        }
    }
}
