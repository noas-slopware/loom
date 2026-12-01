import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Listen Later: what she set aside from an album, track or artist ⋯ menu, newest first. A row opens
// its album or artist (a track plays), ⋯ is that item's menu. Empty: Roon's own sentences.
Kirigami.ScrollablePage {
    id: pg
    title: "Listen Later"
    property var navArgs: ({})
    function reload() { Roon.loadList("listenlater"); }

    readonly property var rows: Roon.list("listenlater")
    RowSnapshot { id: snap; rows: pg.rows; filter: filterField.text }
    // Roon moves items to a "Played" section after the thresholds in Settings; the rows say so (played).
    readonly property int playedCount: snap.items.filter(r => !!r.played).length

    function activate(r) {
        switch (r.kind) {
        case "album": root.openAlbum(r.key); break;
        case "artist": root.openArtist(r.key); break;
        default: Roon.activateRow(r); break;
        }
    }

    Component.onCompleted: reload()
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        visible: pg.rows.count > 0
        contentItem: RowLayout {
            Controls.Label {
                Layout.leftMargin: Kirigami.Units.smallSpacing
                text: Ui.plural(pg.rows.count, "item")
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
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Controls.ToolButton {
                id: llMore
                icon.name: "overflow-menu"
                text: "More"
                display: Controls.AbstractButton.IconOnly
                onClicked: llMenu.popup(llMore, llMore.width - llMenu.implicitWidth, llMore.height)
                Controls.ToolTip.visible: hovered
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
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                placeholderText: "Filter"
            }
        }
    }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        clip: true
        model: snap.items.map(r => Object.assign({}, r, { group: r.played ? "played" : "list" }))
        boundsBehavior: Flickable.StopAtBounds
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
            width: ListView.view.width
            onPressed: hold.consumed = false
            onClicked: if (!hold.consumed) pg.activate(modelData)
            ContextTrigger {
                id: hold
                menuKind: row.modelData.kind === "artist" ? "artist" : row.modelData.kind === "album" ? "album" : "track"
                menuOid: row.modelData.oid || ""
                menuHint: ({ context: "listenLater", listenLaterOid: row.modelData.listenLaterOid || "", title: row.modelData.title, subtitle: row.modelData.subtitle, image: row.modelData.image, round: row.modelData.kind === "artist", albumKey: row.modelData.kind === "album" ? (row.modelData.key || "") : "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                PersonAvatar {
                    visible: row.modelData.kind === "artist"
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                    Layout.preferredHeight: Layout.preferredWidth
                    name: row.modelData.title || ""
                    imageKey: row.modelData.image || ""
                    requestSize: 120
                }
                CoverImage {
                    visible: row.modelData.kind !== "artist"
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: row.modelData.image || ""
                    requestSize: 120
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
                Controls.Label {
                    visible: !!row.modelData.trailing
                    text: row.modelData.trailing || ""
                    color: Kirigami.Theme.disabledTextColor
                    font: Ui.smallFont
                }
                Controls.ToolButton {
                    icon.name: "window-close"
                    text: "Remove from Listen Later"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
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
                    Controls.ToolTip.visible: hovered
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
            visible: pg.rows.count === 0 && pg.rows.loading
            running: visible
        }

        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.rows.count === 0 && !pg.rows.loading
            iconName: "chronometer"
            text: "You're all caught up"
            hint: "Go find more stuff to add to Listen Later"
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
