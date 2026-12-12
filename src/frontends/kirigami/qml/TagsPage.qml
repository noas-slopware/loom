import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Tags browser: "My Tags" title; a scope menu (My Tags / <profile>'s Tags, the Shared Tags
// switch, + New Tag…), sort (Name / Date created / Date modified, current one marked with its
// direction) and Filter; then the tags. A tag opens its page. Empty: "You have no tags".
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    function reload() { Roon.loadList("tags", Roon.tagsView); }

    readonly property var view: Roon.tagsView || ({})
    readonly property var rows: Roon.list("tags")
    readonly property var sortOptions: [{ key: "name", text: "Name" }, { key: "created", text: "Date created" }, { key: "modified", text: "Date modified" }]
    readonly property var sortNow: sortOptions.find(o => o.key === (view.sort || "name")) || sortOptions[0]
    readonly property var otherProfiles: (Roon.profiles || []).filter(p => p.id !== Roon.profileId)
    readonly property string scopeTitle: {
        const p = otherProfiles.find(x => x.id === view.profile);
        return p ? p.name + "'s Tags" : "My Tags";
    }
    readonly property bool filtering: (view.filter || "") !== ""

    title: scopeTitle
    // Screenshot hook: "scope" / "sort" open that menu.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: {
            if (pg.navArgs.shot === "scope") scopeBtn.clicked();
            else if (pg.navArgs.shot === "sort") sortBtn.clicked();
        }
    }
    Component.onCompleted: reload()
    // Screenshot hook ("tags@shotRowMenu"): the first row's right-click menu.
    function shotRowMenu() { const it = list.itemAtIndex(0); if (it) it.shotMenu(); }

    Timer { id: filterTimer; interval: 300; onTriggered: Roon.setTagsView({ filter: filterField.text.trim() }) }
    // Roon's "Filter" link (GMS_get_filter): collapsed it shows the text now applied, "/" or a click expands it into the
    // input, Esc clears and closes it. Ctrl+A / Ctrl+D select all and none.
    property bool filterOpen: false
    function activateFilter() {
        filterOpen = true;
        Qt.callLater(() => { filterField.forceActiveFocus(); filterField.selectAll(); });
    }
    function selectAll() { selState.selectAll(); }
    function selectNone() { selState.end(); }
    readonly property bool selectionActive: selState.active

    // Roon's selection bar: Select (or Ctrl+click) ticks tags; the bar has Shuffle, ⋯ and Delete (when every tag can be deleted).
    SelectionState {
        id: selState
        provider: function () { const out = []; for (let i = 0; i < pg.rows.count; i++) out.push({ oid: pg.rows.get(i).oid, i: i }); return out; }
    }
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(pg.rows.get(i).oid, i); }
    function shotMenu() { shotBar(2); Qt.callLater(() => selBar.openMenu(null)); }
    function shotDelete() { shotBar(2); selBar.shotAsk("delete"); }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: ColumnLayout {
          spacing: 0
          SelectionBar {
            id: selBar
            Layout.fillWidth: true
            visible: selState.active
            sel: selState
            surface: "tags"
            kind: "tag"
            menuContext: "grid"
          }
          RowLayout {
            Layout.fillWidth: true
            visible: !selState.active
            spacing: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                id: scopeBtn
                text: pg.scopeTitle
                down: scopeMenu.visible
                Accessible.role: Accessible.ButtonMenu
                onClicked: scopeMenu.popup(scopeBtn, 0, scopeBtn.height)
                SheetMenu {
                    id: scopeMenu
                    Controls.MenuItem {
                        text: "My Tags"
                        checkable: true
                        checked: !pg.view.profile
                        onTriggered: Roon.setTagsView({ profile: "" })
                    }
                    Repeater {
                        model: pg.otherProfiles
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.name + "'s Tags"
                            checkable: true
                            checked: pg.view.profile === modelData.id
                            onTriggered: Roon.setTagsView({ profile: modelData.id })
                        }
                    }
                    Controls.MenuItem {
                        text: "Shared Tags"
                        icon.name: "group"
                        checkable: true
                        checked: !!pg.view.shared
                        onTriggered: Roon.setTagsView({ shared: !pg.view.shared })
                    }
                    Controls.MenuSeparator {}
                    Controls.MenuItem { text: "New Tag…"; icon.name: "list-add"; onTriggered: root.openCreateTag() }
                }
            }
            Controls.Label {
                text: pg.rows.count === 1 ? "1 tag" : pg.rows.count > 0 ? pg.rows.count + " tags" : ""
                color: Kirigami.Theme.disabledTextColor
            }
            Item { Layout.fillWidth: true }
            Controls.ToolButton {
                visible: pg.rows.count > 0
                icon.name: "edit-select-all"
                text: "Select"
                display: Controls.AbstractButton.IconOnly
                onClicked: selState.active = true
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Select tags (or Ctrl+click)"
            }
            Controls.ToolButton {
                id: sortBtn
                text: "By " + pg.sortNow.text.toLowerCase()
                icon.name: pg.sortNow.key === "name" ? "view-sort-ascending" : "view-sort-descending"
                down: sortMenu.visible
                Accessible.role: Accessible.ButtonMenu
                onClicked: sortMenu.popup(sortBtn, 0, sortBtn.height)
                SheetMenu {
                    id: sortMenu
                    Controls.MenuItem { text: "Sort by"; enabled: false }
                    Controls.MenuSeparator {}
                    Repeater {
                        model: pg.sortOptions
                        delegate: Controls.MenuItem {
                            required property var modelData
                            text: modelData.text
                            checkable: true
                            checked: modelData.key === pg.sortNow.key
                            // Roon marks the chosen order with its direction: Name A to Z, dates newest first.
                            icon.name: checked ? (modelData.key === "name" ? "view-sort-ascending" : "view-sort-descending") : ""
                            onTriggered: Roon.setTagsView({ sort: modelData.key })
                        }
                    }
                }
            }
            Kirigami.LinkButton {
                visible: !pg.filterOpen
                text: pg.filtering ? (pg.view.filter || "").trim() : "Filter"
                font.weight: pg.filtering ? Font.Bold : Font.Normal
                onClicked: pg.activateFilter()
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Filter (/)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            Kirigami.SearchField {
                id: filterField
                visible: pg.filterOpen
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 12
                Layout.minimumWidth: Kirigami.Units.gridUnit * 5
                placeholderText: "Filter"
                text: pg.view.filter || ""
                autoAccept: false   // Enter applies now, typing waits for the timer (autoAccept sent every change twice)
                onTextEdited: filterTimer.restart()
                onAccepted: { filterTimer.stop(); Roon.setTagsView({ filter: text.trim() }); }
                Keys.onEscapePressed: { text = ""; Roon.setTagsView({ filter: "" }); pg.filterOpen = false; }
                onActiveFocusChanged: if (!activeFocus && text.trim() === "") pg.filterOpen = false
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
        model: pg.rows
        boundsBehavior: Flickable.StopAtBounds
        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            width: ListView.view.width
            highlighted: selState.active && selState.isPicked(model.oid)
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active) selState.toggle(model.oid, index);
                else root.openTag(model.key);
            }
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; selState.toggle(row.model.oid, row.index); }
            }
            function shotMenu() { hold.fireCentre(); }
            ContextTrigger {
                id: hold
                menuKind: "tag"
                menuOid: row.model.oid || ""
                menuHint: ({ title: row.model.title || "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.CheckBox {
                    visible: selState.active
                    checked: selState.isPicked(row.model.oid)
                    focusPolicy: Qt.NoFocus
                    onClicked: selState.toggle(row.model.oid, row.index)
                }
                Rectangle {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                    Layout.preferredHeight: Layout.preferredWidth
                    radius: Kirigami.Units.cornerRadius
                    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.18)
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Kirigami.Units.iconSizes.smallMedium
                        height: width
                        source: (row.model.subtitle || "").indexOf("Smart") === 0 ? "tag-new" : "tag"
                        color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
                        isMask: true
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.model.title || ""; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: row.model.subtitle || ""
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.Label {
                    text: row.model.trailing || ""
                    color: Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: !pg.view.ready && pg.rows.count === 0
            running: visible
        }

        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !!pg.view.ready && pg.rows.count === 0
            iconName: "tag"
            text: pg.filtering ? "No tags match \"" + pg.view.filter + "\"" : "You have no tags"
            hint: pg.filtering ? "" : "Tag albums, tracks and artists from their pages, or make one here."
            actionText: pg.filtering ? "" : "New Tag…"
            actionIcon: "list-add"
            onAction: root.openCreateTag()
        }
    }
}
