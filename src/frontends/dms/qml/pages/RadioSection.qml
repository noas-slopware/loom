import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// One section of Roon's Live Radio pages (radiobrowser.broo): a header ("Recently played", "Local stations",
// "Popular stations", "Stations", "Categories"), Roon's "Sort by" dropdown with its up / down flip where the
// section has one, "More" (the section's view-all page), and the cards. Station cards: a click opens the
// station's page, the play button on the cover plays it, right-click / long-press the station menu.
// Category cards open the category.
Column {
    id: root
    property string title
    property var rows: []
    property string kind: "station"        // station | category
    // [{value, label}] for Roon's "Sort by" dropdown; empty = no dropdown.
    property var sortOptions: []
    property string sortValue: ""
    property bool flipped: false
    property int maxRows: 2                // rows of cards before "More"; 0 = all
    property bool showMore: true
    signal sortChosen(string value)
    signal flip
    signal more
    signal openStation(var row)
    signal openCategory(var row)
    // Cards share the row: as many as fit at 184 px, then widened to fill it, so the last column ends on the page gutter.
    readonly property int perRow: Ui.compact ? 2 : Math.max(1, Math.floor((width + Style.spacingM) / (184 + Style.spacingM)))
    readonly property real cardWidth: Math.floor((width - (perRow - 1) * Style.spacingM) * 100 / perRow) / 100
    readonly property var shown: maxRows > 0 ? rows.slice(0, perRow * maxRows) : rows
    visible: rows.length > 0
    spacing: Style.spacingM

    Item {
        visible: root.title !== "" || root.sortOptions.length > 0 || (root.showMore && root.maxRows > 0 && root.rows.length > root.shown.length)
        // On a phone the sort controls sit under the title instead of squeezing it to an ellipsis.
        readonly property bool stacked: Ui.compact && root.title !== "" && root.sortOptions.length > 0
        width: parent.width
        height: stacked ? 40 + Style.spacingXS + Style.buttonHeightXS : 40
        LineText { id: head; y: (40 - height) / 2; text: root.title; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium; width: parent.stacked ? parent.width : Math.min(implicitWidth, parent.width - tools.width - Style.spacingS) }
        Row {
            id: tools
            anchors.right: parent.right
            y: parent.stacked ? 40 + Style.spacingXS : (parent.height - height) / 2
            spacing: Style.spacingXS
            LineText { visible: root.sortOptions.length > 0 && !Ui.compact; anchors.verticalCenter: parent.verticalCenter; text: "SORT BY"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant }
            LoomButton {
                id: sortBtn
                visible: root.sortOptions.length > 0
                variant: "text"
                buttonHeight: Style.buttonHeightXS
                text: (root.sortOptions.find(o => o.value === root.sortValue) || { label: "" }).label
                iconName: "arrow_drop_down"
                iconTrailing: true
                onClicked: sortMenu.open()
                ActionMenu {
                    id: sortMenu
                    y: sortBtn.height
                    items: root.sortOptions.map(o => ({ text: o.label, action: o.value, checked: o.value === root.sortValue }))
                    onTriggered: a => root.sortChosen(a)
                }
            }
            LoomIconButton { visible: root.sortOptions.length > 0; buttonSize: Style.buttonHeightXS; iconName: root.flipped ? "arrow_upward" : "arrow_downward"; tooltipText: root.flipped ? "Ascending" : "Descending"; onClicked: root.flip() }
            LoomButton { visible: root.showMore && root.maxRows > 0 && root.rows.length > root.shown.length; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "More"; onClicked: root.more() }
        }
    }
    Flow {
        width: parent.width
        spacing: Style.spacingM
        Repeater {
            model: root.shown
            delegate: Item {
                id: card
                required property var modelData
                width: root.cardWidth
                height: root.kind === "category" ? root.cardWidth * 0.6 : root.cardWidth + 64
                // Category: Roon's image card with the name on it.
                Item {
                    visible: root.kind === "category"
                    anchors.fill: parent
                    CoverArt { anchors.fill: parent; imageKey: card.modelData.image || ""; radius: Style.cornerRadiusL; placeholderIcon: "category"; requestSize: 400 }
                    Rectangle {
                        anchors.fill: parent
                        radius: Style.cornerRadiusL
                        color: Style.withAlpha(Style.primary, card.modelData.image ? 0.45 : 0.9)
                    }
                    LineText {
                        anchors.fill: parent; anchors.margins: Style.spacingM
                        verticalAlignment: Text.AlignBottom
                        text: card.modelData.title || ""
                        color: Style.onPrimary
                        font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text)
                        font.pixelSize: Style.fontSizeXLarge
                        renderType: Text.QtRendering
                        wrapMode: Text.WordWrap
                    }
                    StateLayer { id: catArea; stateColor: Style.onPrimary; cornerRadius: Style.cornerRadiusL; anchors.fill: parent; onClicked: root.openCategory(card.modelData) }
                }
                AlbumCell {
                    visible: root.kind === "station"
                    width: parent.width
                    imageKey: card.modelData.image || ""
                    title: card.modelData.title || ""
                    subtitle: card.modelData.subtitle || ""
                    detail: card.modelData.detail || ""
                    playable: true
                    onPlayClicked: Roon.activateRow(card.modelData)
                    onClicked: root.openStation(card.modelData)
                    menuKind: card.modelData.oid ? "station" : ""
                    menuOid: card.modelData.oid || ""
                    menuHint: ({ context: "stationPage", title: card.modelData.title || "", subtitle: card.modelData.subtitle || "", image: card.modelData.image || "", key: card.modelData.key || "" })
                }
            }
        }
    }
}
