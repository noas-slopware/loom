import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// One list for Roon's row browsers (Tracks, Compositions, History, Listen Later,
// stations, tags...): M3E segmented rows. Rows have roles title, subtitle,
// detail, image, trailing and key; a page fills the model and says what a click does.
Item {
    id: root
    property var rows: null
    property string title
    property string noun
    property string subtitleText: ""
    property string emptyText: "Nothing here yet."
    // Empty state (M3: icon, headline, supporting text, an action): a card in the pane, not
    // a lone subtitle. emptyTitle "" = emptyText alone; emptyActionText "" = no button.
    property string emptyTitle: ""
    property string emptyIcon: placeholderIcon
    property string emptyActionText: ""
    signal emptyAction
    // A row role to group rows under headings (History's days).
    property string sectionRole: ""
    property string placeholderIcon: "music_note"
    property bool circleArt: false
    property bool showArt: true
    signal activated(var row)
    signal moreRequested(var row, var anchorItem)
    signal removeRequested(var row)
    // The bar's Edit (History's editor).
    signal editRequested
    signal moved(var fromRow, var toRow)
    property bool showMore: false
    // Right-click / long-press opens the item menu of this kind (rows without a ⋯ of their own): the oid is the row's, the hint what it shows.
    property string menuKind: ""
    property var menuOidOf: row => row.oid || ""
    property var menuHintOf: row => ({ title: row.title || "", subtitle: row.subtitle || "", image: row.image || "" })
    property bool showRemove: false
    property bool reorderable: false
    // Optional per-row extras: the trailing text (History's "Played" time and "x% / m:ss"), Roon's red tags after the
    // title ("Unavailable", "Corrupt", " Live": [{text, color}]), and a play button (Listen Later's play_button_logic).
    property var trailingOf: null
    property var tagsOf: null
    property var playableOf: null
    signal playRequested(var row)
    // Header art: up to four covers in a mosaic left of the title (Listen Later's gradient header).
    property var headerImages: []
    // Extra header content under the title (a playlist's play buttons...).
    property Component headerExtra: null
    property bool ownTitle: false   // headerExtra shows the title (a playlist's hero)
    property var rowFilter: null     // page hooks: which rows show, and the line under the title
    property var subtitleOf: null
    // Optional per-row links in the line under the title (History's artist and album): [{text, kind: "artist" | "album", key}].
    property var linksOf: null
    signal linkActivated(string kind, string key)
    // Selection mode ("Select", Ctrl+click): rows show a checkbox, a click ticks them, the bar at the bottom is loomd's
    // `selectionBar` for this surface. selectRole is the row role that names a row ("playOid"); a page that sets it also sets
    // selSurface / selKind / selPage ("" when the list has no query behind it: Select all then picks the loaded rows) /
    // selContext, and selCallKind + selCallOidOf when the calls name something else than the key (a playlist's items).
    property string selectRole: ""
    property string selSurface: ""
    property string selKind: ""
    property string selPage: ""
    property string selContext: "grid"
    property string selCallKind: ""
    property var selCallOidOf: null
    readonly property alias sel: listSel
    readonly property bool selecting: listSel.active
    SelectionState {
        id: listSel
        surface: root.selSurface; kind: root.selKind; page: root.selPage; context: root.selContext
        callKind: root.selCallKind !== "" ? root.selCallKind : root.selKind
        callOidOf: root.selCallOidOf
        loadedRows: function () {
            const out = [];
            if (!root.rows || !root.selectRole) return out;
            for (let i = 0; i < root.rows.count; i++) { const r = root.rows.get(i); if (r && r[root.selectRole]) out.push({ key: r[root.selectRole], row: r }); }
            return out;
        }
    }
    function toggleSelected(row) { const k = row ? row[selectRole] : ""; if (k) listSel.toggle(String(k), row); }
    function jumpTo(i) { list.positionViewAtIndex(i, ListView.Beginning); }
    function jumpToIndex(i) { jumpTo(i); }
    function closeSelection() { listSel.close(); }
    function shotPick(n) { listSel.begin(); for (let i = 0; i < n && root.rows && i < root.rows.count; i++) root.toggleSelected(root.rows.get(i)); }
    Keys.onEscapePressed: if (selecting) closeSelection()
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: listSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: listSel.selectNone() }

    readonly property real margin: Style.spacingXL

    DListView {
        footer: Item { width: 1; height: Ui.pageEndInset }
        id: list
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.rows
        // The header grows while its parts load (the playlist's cover and buttons arrive after the page opens). A view that
        // sat at the top would be left scrolled by the growth and hide the title: keep it at the top.
        property real headerH: 0
        Connections {
            target: list.headerItem
            function onHeightChanged() {
                const h = list.headerItem.height, d = h - list.headerH;
                if (list.headerH > 0 && d > 0 && Math.abs((list.contentY - list.originY) - d) < 2)
                    list.positionViewAtBeginning();
                list.headerH = h;
            }
        }
        header: Column {
            width: list.width
            bottomPadding: Style.spacingL
            spacing: Style.spacingL
            Row {
                visible: root.headerImages.length > 0
                spacing: 2
                Repeater {
                    model: root.headerImages.slice(0, 4)
                    delegate: CoverArt { required property var modelData; width: 56; height: 56; radius: Style.cornerRadiusS; imageKey: modelData || ""; requestSize: 112 }
                }
            }
            PageHeader {
                visible: root.title !== "" && !root.ownTitle
                title: root.title
                subtitle: root.subtitleText !== "" ? root.subtitleText
                        : root.rows && root.rows.count > 0 ? Ui.countOf(root.rows.count, root.noun)
                        : root.rows && root.rows.loading ? "" : root.emptyTitle !== "" ? "" : root.emptyText
            }
            LoadingState { visible: root.title !== "" && !root.ownTitle && !!root.rows && !!root.rows.loading && root.rows.count === 0; width: parent.width }
            Loader { sourceComponent: root.headerExtra; active: root.headerExtra !== null }
            Rectangle {
                readonly property bool empty: !!root.rows && root.rows.count === 0 && !root.rows.loading && root.emptyTitle !== ""
                visible: empty
                width: parent.width
                height: emptyCol.height + (Style.spacingXL + Style.spacingS) * 2
                radius: Style.cornerRadiusXL
                color: Style.hostChipSurface
                Column {
                    id: emptyCol
                    anchors.centerIn: parent
                    width: parent.width - (Style.spacingXL + Style.spacingS) * 2
                    spacing: Style.spacingS
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 64; height: 64; radius: 32
                        color: Style.secondaryContainer
                        DIcon { anchors.centerIn: parent; name: root.emptyIcon; size: Style.iconSizeLarge; color: Style.onSecondaryContainer }
                    }
                    Item { width: 1; height: Style.spacingXS }
                    LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.emptyTitle; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
                    LineText { width: parent.width; visible: text !== ""; horizontalAlignment: Text.AlignHCenter; text: root.emptyText; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    Item { width: 1; height: Style.spacingS; visible: root.emptyActionText !== "" }
                    LoomButton {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: root.emptyActionText !== ""
                        variant: "tonal"
                        text: root.emptyActionText
                        onClicked: root.emptyAction()
                    }
                }
            }
        }
        section.property: root.sectionRole
        section.criteria: ViewSection.FullString
        section.delegate: Item {
            required property string section
            width: list.width
            height: section === "" ? 0 : sectionText.height
            LineText {
                id: sectionText
                visible: parent.section !== ""
                text: parent.section
                topPadding: Style.spacingL
                bottomPadding: Style.spacingS
                leftPadding: Style.spacingS
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                color: Style.primary
            }
        }
        delegate: ListRow {
            id: row
            required property int index
            required property var model
            width: list.width
            visible: !root.rowFilter || root.rowFilter(row.model)   // page hook: a filter over the rows
            height: visible ? 64 : 0
            // Segmented groups: outer corners at the list's ends and around each section.
            first: index === 0 || (root.sectionRole !== "" && ListView.section !== ListView.previousSection)
            last: index === list.count - 1 || (root.sectionRole !== "" && ListView.section !== ListView.nextSection)
            readonly property bool nowPlaying: !!row.model.trackKey && row.model.trackKey === Roon.nowPlayingInfo.trackKey
            // The whole row (the model has only its roles; History and Listen Later read more).
            readonly property var full: root.rows ? root.rows.get(index) || ({}) : ({})
            readonly property bool ticked: root.selecting && !!root.selectRole && listSel.ticked(row.model[root.selectRole])
            selectable: !!root.selectRole
            onSelectRequested: { if (!listSel.active) listSel.begin(); root.toggleSelected(root.rows.get(index)); }
            selected: nowPlaying || ticked
            onClicked: root.selecting ? root.toggleSelected(root.rows.get(index)) : root.activated(root.rows.get(index))
            onContextRequested: (x, y) => { if (root.showMore) root.moreRequested(root.rows.get(index), row.pointerAt(x, y)); }
            menuKind: root.showMore ? "" : root.menuKind
            menuOid: root.menuKind !== "" ? root.menuOidOf(row.model) : ""
            menuHint: root.menuKind !== "" ? root.menuHintOf(row.model) : ({})
            DCheck {
                visible: root.selecting
                width: 40
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                checked: row.ticked
                onToggled: root.toggleSelected(root.rows.get(row.index))
                Accessible.name: "Select " + (row.model.title || "")
            }
            Row {
                anchors.left: parent.left
                anchors.leftMargin: root.selecting ? 44 : 0
                anchors.right: trailingText.left
                anchors.rightMargin: Style.spacingL
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingL
                // The playing track: bars over its cover (or in its place without art).
                Item {
                    width: root.showArt ? 44 : 18; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.nowPlaying
                    Rectangle { anchors.fill: parent; visible: root.showArt; radius: Style.cornerRadiusS; color: Style.withAlpha(Style.secondaryContainer, 0.85); z: 1 }
                    NowPlayingBars { anchors.centerIn: parent; z: 2; color: Style.onSecondaryContainer }
                }
                CoverArt {
                    visible: root.showArt && !row.nowPlaying
                    width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    circle: root.circleArt
                    radius: Style.cornerRadiusS
                    requestSize: 88
                    imageKey: row.model.image || ""
                    placeholderIcon: root.placeholderIcon
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (root.showArt ? 44 + Style.spacingL : 0)
                    Row {
                        width: parent.width
                        spacing: Style.spacingS
                        readonly property var tags: root.tagsOf ? root.tagsOf(row.full) : []
                        LineText { width: Math.min(implicitWidth, parent.width - tagRow.width - (tagRow.visible ? Style.spacingS : 0)); text: row.model.title || ""; font.pixelSize: Style.fontSizeLarge }
                        Row {
                            id: tagRow
                            visible: parent.tags.length > 0
                            spacing: Style.spacingXS
                            anchors.verticalCenter: parent.verticalCenter
                            Repeater {
                                model: parent.parent.tags
                                delegate: LineText { required property var modelData; text: modelData.text; color: modelData.color || Style.error; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium }
                            }
                        }
                    }
                    Row {
                        id: linkLine
                        readonly property var links: root.linksOf ? root.linksOf(row.full) : []
                        visible: links.length > 0
                        width: parent.width
                        spacing: Style.spacingXS
                        Repeater {
                            model: linkLine.links
                            delegate: Row {
                                id: lk
                                required property var modelData
                                required property int index
                                spacing: Style.spacingXS
                                LineText { id: lkDot; visible: lk.index > 0; text: "\u00b7"; color: Style.onSurfaceVariant }
                                // The line's last link that doesn't fit elides at the row's text edge (a long album title ran
                                // under the row's buttons on a phone); links past it get no width.
                                LinkText {
                                    width: Math.max(0, Math.min(implicitWidth, linkLine.width - lk.x - (lkDot.visible ? lkDot.width + lk.spacing : 0)))
                                    visible: width > 0
                                    elide: Text.ElideRight
                                    text: lk.modelData.text; linkEnabled: !!lk.modelData.key; color: Style.onSurfaceVariant; onActivated: root.linkActivated(lk.modelData.kind, lk.modelData.key)
                                }
                            }
                        }
                    }
                    LineText {
                        width: parent.width
                        visible: text !== "" && !linkLine.visible
                        text: root.subtitleOf ? root.subtitleOf(row.model) : [row.model.subtitle || "", row.model.detail || "", Ui.compact ? (root.trailingOf ? root.trailingOf(row.full) : row.model.trailing || "") : ""].filter(s => s !== "").join(" · ")
                        color: Style.onSurfaceVariant
                    }
                }
            }
            LoomIconButton {
                id: playButton
                visible: !!root.playableOf && root.playableOf(row.full)
                width: visible ? Style.buttonHeightS : 0
                anchors.right: root.showRemove ? removeButton.left : (root.showMore ? moreButton.left : parent.right)
                anchors.verticalCenter: parent.verticalCenter
                iconName: "play_arrow"
                tooltipText: "Play now"
                onClicked: root.playRequested(root.rows.get(row.index))
            }
            LoomIconButton {
                id: moreButton
                visible: root.showMore
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                iconName: "more_horiz"
                tooltipText: "More"
                onClicked: root.moreRequested(root.rows.get(row.index), moreButton)
            }
            LoomIconButton {
                id: removeButton
                visible: root.showRemove
                anchors.right: root.showMore ? moreButton.left : parent.right
                anchors.rightMargin: root.showMore ? 2 : 0
                anchors.verticalCenter: parent.verticalCenter
                iconName: "close"
                tooltipText: "Remove"
                onClicked: root.removeRequested(root.rows.get(row.index))
            }
            Row {
                id: reorderButtons
                visible: root.reorderable
                anchors.right: root.showRemove ? removeButton.left : (root.showMore ? moreButton.left : parent.right)
                anchors.rightMargin: (root.showRemove || root.showMore) ? 2 : 0
                anchors.verticalCenter: parent.verticalCenter
                spacing: 0
                LoomIconButton {
                    iconName: "arrow_upward"
                    tooltipText: "Move up"
                    enabled: row.index > 0
                    onClicked: if (row.index > 0) root.moved(root.rows.get(row.index), root.rows.get(row.index - 1))
                }
                LoomIconButton {
                    iconName: "arrow_downward"
                    tooltipText: "Move down"
                    enabled: row.index < list.count - 1
                    onClicked: if (row.index < list.count - 1) root.moved(root.rows.get(row.index), root.rows.get(row.index + 1))
                }
            }
            LineText {
                id: trailingText
                // Compact windows fold it into the second line, where it has room.
                visible: !Ui.compact
                width: visible ? implicitWidth : 0
                anchors.right: root.reorderable ? reorderButtons.left : playButton.visible ? playButton.left : (root.showRemove ? removeButton.left : (root.showMore ? moreButton.left : parent.right))
                anchors.rightMargin: (root.reorderable || root.showRemove || root.showMore) ? Style.spacingS : 0
                anchors.verticalCenter: parent.verticalCenter
                text: root.trailingOf ? root.trailingOf(row.full) : row.model.trailing || ""
                color: Style.onSurfaceVariant
                font.features: { "tnum": 1 }
            }
        }
    }
    SelectionBar { sel: listSel; visible: listSel.active; onEditRequested: root.editRequested() }
}
