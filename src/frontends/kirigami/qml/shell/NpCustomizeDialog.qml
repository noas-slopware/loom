import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Now Playing's "Customize" (Roon, DMS NpCustomizeDialog): the pages in order (move up/down),
// each with a switch; the Now playing page's background (Album art / Artist photo); "Show track
// format". Saved at once in Roon's nowplaying_pages_v2 shape ({type, bg, checked}). "Clean" stays
// in the stored list (the order round-trips) but isn't offered.
SheetDialog {
    id: root
    readonly property var names: ({
        Nowplaying: "Album art", Disc: "Disc art", Lyrics: "Lyrics", Composition: "Composition description",
        Review: "Album review", Bio: "Artist bio", Credits: "Track credits", Clean: "Artist photo"
    })
    title: "Customize"
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [ Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() } ]

    property var pages: []
    // Roon's list has every page; one the stored list lacks (a file from before Disc art) is added after Album art, off.
    onAboutToShow: {
        const l = (Roon.nowPlayingPages || []).map(p => ({ type: String(p.type), bg: p.bg === undefined ? "Album" : p.bg, checked: !!p.checked }));
        for (const t of ["Disc", "Clean"]) {
            if (!l.some(p => p.type === t))
                l.splice(t === "Disc" ? Math.min(1, l.length) : l.length, 0, { type: t, bg: t === "Clean" ? null : "Album", checked: false });
        }
        pages = l;
    }
    function save(list) {
        pages = list;
        Roon.nowPlayingPages = list;
    }
    // Moves among the shown pages only (Clean keeps its slot).
    function move(i, dir) {
        const l = pages.slice();
        let j = i + dir;
        while (j >= 0 && j < l.length && !names[l[j].type])
            j += dir;
        if (j < 0 || j >= l.length)
            return;
        const t = l[i]; l[i] = l[j]; l[j] = t;
        save(l);
    }
    function set(i, key, value) {
        const l = pages.map(p => Object.assign({}, p));
        l[i][key] = value;
        save(l);
    }

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: "Pages to show, in this order."
            color: Kirigami.Theme.disabledTextColor
            wrapMode: Text.Wrap
        }
        Repeater {
            model: root.pages
            delegate: ColumnLayout {
                id: row
                required property var modelData
                required property int index
                visible: !!root.names[modelData.type]
                Layout.fillWidth: true
                spacing: 0
                RowLayout {
                    id: pageRow
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Switch {
                        id: pageSwitch
                        checked: row.modelData.checked
                        onToggled: root.set(row.index, "checked", checked)
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.names[row.modelData.type] || row.modelData.type
                        elide: Text.ElideRight
                    }
                    Controls.ToolButton {
                        icon.name: "go-up"
                        text: "Move up"
                        display: Controls.AbstractButton.IconOnly
                        enabled: root.pages.slice(0, row.index).some(p => !!root.names[p.type])
                        onClicked: root.move(row.index, -1)
                    }
                    Controls.ToolButton {
                        icon.name: "go-down"
                        text: "Move down"
                        display: Controls.AbstractButton.IconOnly
                        enabled: root.pages.slice(row.index + 1).some(p => !!root.names[p.type])
                        onClicked: root.move(row.index, 1)
                    }
                }
                // Loom's own extra (Roon has no such choice): the Now playing page's backdrop is the cover or the artist's photo.
                RowLayout {
                    visible: row.modelData.type === "Nowplaying" && row.modelData.checked
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing + pageSwitch.implicitWidth + Kirigami.Units.smallSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    Layout.bottomMargin: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Background:" }
                    Controls.ComboBox {
                        Layout.fillWidth: true
                        model: ["Album art", "Artist photo"]
                        currentIndex: row.modelData.bg === "Artist" ? 1 : 0
                        onActivated: index => root.set(row.index, "bg", index === 1 ? "Artist" : "Album")
                    }
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing; Layout.bottomMargin: Kirigami.Units.smallSpacing }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Switch {
                checked: Roon.nowPlayingFormat
                onToggled: Roon.nowPlayingFormat = checked
            }
            Controls.Label { Layout.fillWidth: true; text: "Show track format"; elide: Text.ElideRight }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing
            visible: Roon.features.metadataEdit   // the gallery comes with the album editor
            Controls.Switch {
                checked: !!Roon.prefs.nowPlayingRotateArt
                onToggled: Roon.setPref("nowPlayingRotateArt", checked)
            }
            Controls.Label { Layout.fillWidth: true; text: "Album art: Cycle through gallery"; elide: Text.ElideRight }
        }
    }
}
