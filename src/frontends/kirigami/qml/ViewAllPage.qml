import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's album "view all" pages (Daily Picks, HM-12; Discover's genre box, HM-57): a hero with the title, the
// Filter box (key "/"), the albums as a wrapping grid, and the selection bar (^A selects all, ^D none).
// byYear puts the release year over the first album of each year, a muted year on the others.
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    property string kicker: ""        // the small all-caps line over the title
    property string heading: ""
    property string subline: ""
    property var albums: []
    property bool byYear: false
    property string filterText: ""
    title: heading

    readonly property bool selectionActive: selState.active
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36

    function yearOf(r) {
        const m = String(r.date || r.releaseDate || "").match(/(?:1[5-9]|20)\d\d/);
        return m ? m[0] : "";
    }
    // Newest release first when the year labels are on (Roon orders the genre box by release).
    readonly property var ordered: {
        const a = (albums || []).slice();
        if (byYear)
            a.sort((x, y) => (Number(yearOf(y)) || 0) - (Number(yearOf(x)) || 0));
        return a;
    }
    readonly property var shown: {
        const q = filterText.trim().toLowerCase();
        if (q === "")
            return ordered;
        return ordered.filter(r => [r.title, r.artist, r.subtitle, r.detail, r.format].some(f => String(f || "").toLowerCase().indexOf(q) >= 0));
    }

    function activateFilter() { filterField.forceActiveFocus(); filterField.selectAll(); }
    function selectAll() { selState.active = true; selState.selectAll(); }
    function selectNone() { selState.selectNone(); }
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1) && i < shown.length; i++) selState.toggle(shown[i].oid, i, "", shown[i].key); }
    function shotFilter(text) { filterText = text || "zzzz"; }

    SelectionState {
        id: selState
        provider: function () { return pg.shown.map((r, i) => ({ oid: r.oid, i: i, extra: r.key })); }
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
                surface: "albums"
                kind: "album"
                menuContext: "grid"
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !selState.active
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    text: pg.filterText.trim() !== "" ? pg.shown.length + " of " + Ui.plural(pg.ordered.length, "album") : Ui.plural(pg.ordered.length, "album")
                    color: Kirigami.Theme.disabledTextColor
                }
                Item { Layout.fillWidth: true }
                Controls.ToolButton {
                    visible: pg.ordered.length > 0
                    icon.name: "edit-select-all"
                    text: "Select"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: selState.active = true
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Select albums (or Ctrl+click)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Kirigami.SearchField {
                    id: filterField
                    Layout.fillWidth: pg.compact
                    Layout.preferredWidth: pg.compact ? -1 : Kirigami.Units.gridUnit * 12
                    Layout.rightMargin: Kirigami.Units.smallSpacing
                    placeholderText: "Filter"
                    text: pg.filterText
                    onTextEdited: pg.filterText = text
                    Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && text === "")
                    Controls.ToolTip.text: "Filter (/)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }
    }

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * 11)))
        readonly property real yearRow: pg.byYear ? Kirigami.Units.gridUnit * 2.2 : 0
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: probe.implicitHeight + Ui.gridRowGap + yearRow
        // Row height from a real cell plus Ui.gridRowGap, as the album grid.
        AlbumCell { id: probe; visible: false; width: grid.cellWidth - grid.gap; title: "X"; subtitle: "X"; detail: "X" }
        model: pg.shown
        boundsBehavior: Flickable.StopAtBounds

        // The hero: the kicker, the title and the date over a soft glow of the highlight colour.
        header: Item {
            width: grid.width
            height: hero.implicitHeight + Kirigami.Units.gridUnit * 2
            Rectangle {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.smallSpacing
                radius: Kirigami.Units.cornerRadius * 2
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.28) }
                    GradientStop { position: 1.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.04) }
                }
            }
            ColumnLayout {
                id: hero
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: Kirigami.Units.gridUnit
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    visible: pg.kicker !== "" || pg.subline !== ""
                    text: (pg.kicker + (pg.kicker !== "" && pg.subline !== "" ? "  ·  " : "") + pg.subline).toUpperCase()
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1
                    color: Kirigami.Theme.disabledTextColor
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 1
                    text: pg.heading
                    wrapMode: Text.WordWrap
                }
            }
        }

        delegate: Item {
            id: cell
            required property int index
            required property var modelData
            readonly property string year: pg.byYear ? pg.yearOf(modelData) : ""
            readonly property bool firstOfYear: year !== "" && (index === 0 || pg.yearOf(pg.shown[index - 1]) !== year)
            width: grid.cellWidth
            height: grid.cellHeight
            Controls.Label {
                id: yearLabel
                visible: cell.year !== ""
                x: Kirigami.Units.smallSpacing
                width: parent.width - grid.gap
                height: grid.yearRow
                verticalAlignment: Text.AlignVCenter
                text: cell.year
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * (cell.firstOfYear ? 1.8 : 1.0)
                font.weight: cell.firstOfYear ? Font.Bold : Font.Normal
                color: cell.firstOfYear ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            }
            AlbumCell {
                y: grid.yearRow
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.modelData.image || ""
                title: cell.modelData.title || ""
                subtitle: cell.modelData.artist || ""
                detail: cell.modelData.format || ""
                compilation: !!cell.modelData.compilation
                rating: cell.modelData.rating === undefined ? -1 : cell.modelData.rating
                ratingMine: cell.modelData.ratingMine !== false
                isPick: !!cell.modelData.isPick
                playable: !!cell.modelData.key
                menuKind: "album"
                menuOid: cell.modelData.oid || ""
                menuKey: cell.modelData.key || ""
                selectMode: selState.active
                picked: selState.isPicked(cell.modelData.oid || "")
                onClicked: selState.active ? selState.toggle(cell.modelData.oid || "", cell.index, "", cell.modelData.key) : root.openAlbum(cell.modelData.key)
                onCtrlClicked: selState.toggle(cell.modelData.oid || "", cell.index, "", cell.modelData.key)
                onPlayClicked: Roon.playAlbum(cell.modelData.key, "now")
            }
        }

        // An empty row: the filter matched nothing (or the list is empty).
        footer: Item {
            width: grid.width
            height: grid.count === 0 ? Kirigami.Units.gridUnit * 10 : 0
            visible: grid.count === 0
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                text: pg.filterText.trim() !== "" ? "Nothing matches “" + pg.filterText.trim() + "”" : "Nothing here yet."
                icon.name: "view-filter"
            }
        }
    }
}
