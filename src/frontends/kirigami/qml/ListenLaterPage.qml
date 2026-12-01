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
            Kirigami.SearchField {
                id: filterField
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                placeholderText: "Filter"
            }
        }
    }

    ListView {
        id: list
        clip: true
        model: snap.items
        boundsBehavior: Flickable.StopAtBounds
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
                menuHint: ({ title: row.modelData.title, subtitle: row.modelData.subtitle, image: row.modelData.image, round: row.modelData.kind === "artist", albumKey: row.modelData.kind === "album" ? (row.modelData.key || "") : "" })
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
                                             { title: r.title, subtitle: r.subtitle, image: r.image });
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
