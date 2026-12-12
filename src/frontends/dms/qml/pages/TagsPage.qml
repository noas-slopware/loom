import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Tags browser: "My Tags" title; a scope menu (My Tags / <profile>'s Tags, the Shared
// Tags switch, + New Tag…), sort (Name / Date created / Date modified) and Filter; then the
// tags. A tag opens its page. Empty: "You have no tags".
Item {
    id: root
    signal openTag(string id)
    signal newTag
    readonly property real margin: Ui.spacingXL
    readonly property var view: Roon.tagsView
    readonly property var rows: Roon.list("tags")
    property bool filtering: (view.filter || "") !== ""
    // Roon's selection bar on the Tags browser: count, play (Shuffle), ⋯ and Delete (not on phones, every tag deletable).
    readonly property alias sel: tagSel
    readonly property bool selecting: tagSel.active
    SelectionState {
        id: tagSel
        surface: "tags"; kind: "tag"; context: "grid"
        loadedRows: function () { const out = []; for (let i = 0; i < root.rows.count; i++) { const r = root.rows.get(i); if (r && r.oid) out.push({ key: String(r.oid), row: { oid: String(r.oid), key: r.key } }); } return out; }
    }
    function closeSelection() { tagSel.close(); }
    function shotPick(n) { tagSel.begin(); for (let i = 0; i < n && i < root.rows.count; i++) { const r = root.rows.get(i); if (r.oid) tagSel.toggle(String(r.oid), { oid: String(r.oid), key: r.key }); } }
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: tagSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: tagSel.selectNone() }
    // The shell's "/" shortcut: show the Filter field (it takes the focus when it appears).
    function focusFilter() { filtering = true; }
    // Roon's SORT BY options, in its order.
    readonly property var sortOptions: [{ key: "name", text: "Name" }, { key: "created", text: "Date created" }, { key: "modified", text: "Date modified" }]
    readonly property string sortText: (sortOptions.find(o => o.key === (view.sort || "name")) || sortOptions[0]).text
    // Whose tags: "" = the current profile; others by id, from Roon.profiles.
    readonly property var otherProfiles: Roon.profiles.filter(p => p.id !== Roon.profileId)
    readonly property string scopeTitle: {
        const p = root.otherProfiles.find(x => x.id === root.view.profile);
        return p ? p.name + "'s Tags" : "My Tags";
    }

    // The buttons live in the list's header: they hand themselves over for the menus' anchors.
    property Item scopeAnchor
    property Item sortAnchor
    function openScopeMenu() { const p = scopeAnchor.mapToItem(root, 0, scopeAnchor.height + Ui.spacingXS); scopeMenu.x = p.x; scopeMenu.y = p.y; scopeMenu.open(); }
    function openSortMenu() {
        const p = sortAnchor.mapToItem(root, 0, sortAnchor.height + Ui.spacingXS);
        sortMenu.x = Math.min(p.x, root.width - sortMenu.width - Ui.spacingS);
        sortMenu.y = p.y;
        sortMenu.open();
    }

    Component.onCompleted: Roon.loadList("tags", Roon.tagsView)

    ListView {
        id: list
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: list }
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.rows
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        header: Column {
            width: list.width
            bottomPadding: Ui.spacingL
            spacing: Ui.spacingL
            PageHeader {
                title: root.scopeTitle
                subtitle: root.rows.count === 1 ? "1 tag" : root.rows.count > 0 ? root.rows.count + " tags" : ""
            }
            Item {
                width: parent.width
                height: Ui.compact ? Ui.buttonHeightXS * 2 + Ui.spacingS : Ui.buttonHeightXS
                DButton {
                    id: scopeButton
                    Component.onCompleted: root.scopeAnchor = scopeButton
                    anchors.verticalCenter: Ui.compact ? undefined : parent.verticalCenter
                    anchors.top: Ui.compact ? parent.top : undefined
                    anchors.topMargin: 0
                    variant: "tonal"
                    text: root.scopeTitle
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: root.openScopeMenu()
                }
                Row {
                    id: toolsRow
                    // On a phone the tools drop under the sort / scope button.
                    anchors.right: Ui.compact ? undefined : parent.right
                    anchors.left: Ui.compact ? parent.left : undefined
                    anchors.verticalCenter: Ui.compact ? undefined : parent.verticalCenter
                    anchors.top: Ui.compact ? parent.top : undefined
                    anchors.topMargin: Ui.compact ? Ui.buttonHeightXS + Ui.spacingS : 0
                    spacing: Ui.spacingXS
                    Rectangle {
                        visible: root.filtering
                        onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                        width: 220
                        height: Ui.buttonHeightXS
                        radius: height / 2
                        color: Theme.surfaceContainerHighest
                        anchors.verticalCenter: parent.verticalCenter
                        TextInput {
                            id: filterInput
                            anchors.fill: parent
                            anchors.leftMargin: Ui.spacingM
                            anchors.rightMargin: Ui.spacingM
                            verticalAlignment: TextInput.AlignVCenter
                            font.family: Theme.fontFamily
                            font.pixelSize: Ui.fontSizeMedium
                            color: Theme.onSurface
                            clip: true
                            text: root.view.filter || ""
                            onTextEdited: filterDelay.restart()
                            Keys.onEscapePressed: { text = ""; root.filtering = false; Roon.setTagsView({ filter: "" }); }
                        }
                        Timer { id: filterDelay; interval: 300; onTriggered: Roon.setTagsView({ filter: filterInput.text }) }
                    }
                    DButton {
                        id: sortButton
                        Component.onCompleted: root.sortAnchor = sortButton
                        variant: "tonal"
                        text: "By " + root.sortText.toLowerCase()
                        iconName: "arrow_drop_down"
                        iconTrailing: true
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: root.openSortMenu()
                    }
                    DButton {
                        variant: root.selecting ? "filled" : "tonal"
                        text: "Select"
                        iconName: "checklist"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: tagSel.toggleMode()
                    }
                    DButton {
                        variant: root.filtering ? "filled" : "tonal"
                        text: "Filter"
                        iconName: "search"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: {
                            root.filtering = !root.filtering;
                            if (root.filtering)
                                filterInput.forceActiveFocus();
                            else {
                                filterInput.text = "";
                                Roon.setTagsView({ filter: "" });
                            }
                        }
                    }
                }
            }
            LoadingState {
                visible: !root.view.ready
                width: parent.width
            }
            EmptyState {
                visible: !!root.view.ready && root.rows.count === 0
                width: parent.width
                icon: "sell"
                text: (root.view.filter || "") !== "" ? "No tags match “" + root.view.filter + "”" : "You have no tags"
                hint: (root.view.filter || "") !== "" ? "" : "Tag albums, tracks and artists from their pages, or make one here."
                actionText: (root.view.filter || "") !== "" ? "" : "New tag…"
                actionIcon: "add"
                onAction: root.newTag()
            }
        }
        delegate: ListRow {
            id: row
            required property int index
            required property var model
            width: list.width
            height: 64
            first: index === 0
            last: index === list.count - 1
            readonly property bool ticked: root.selecting && tagSel.ticked(row.model.oid)
            selected: ticked
            selectable: !!row.model.oid
            onClicked: root.selecting ? tagSel.toggle(String(row.model.oid || ""), { oid: String(row.model.oid || ""), key: row.model.key }) : root.openTag(row.model.key)
            onSelectRequested: { if (!tagSel.active) tagSel.begin(); tagSel.toggle(String(row.model.oid || ""), { oid: String(row.model.oid || ""), key: row.model.key }); }
            // Tag rows carry only the TagId so far; loomd's tag calls fall back to the open tag without an object id, so no oid, no menu.
            menuKind: row.model.oid ? "tag" : ""
            menuOid: row.model.oid || ""
            menuHint: ({ title: row.model.title || "", play: false })
            DCheck {
                visible: root.selecting
                width: 40
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                checked: row.ticked
                onToggled: tagSel.toggle(String(row.model.oid || ""), { oid: String(row.model.oid || ""), key: row.model.key })
                Accessible.name: "Select " + (row.model.title || "")
            }
            Row {
                anchors.left: parent.left
                anchors.leftMargin: root.selecting ? 44 : 0
                anchors.right: trailingText.left
                anchors.rightMargin: Ui.spacingL
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingL
                Rectangle {
                    width: 44; height: 44
                    radius: Theme.radius("s")
                    color: Theme.secondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { anchors.centerIn: parent; name: (row.model.subtitle || "").indexOf("Smart") === 0 ? "auto_awesome" : "sell"; color: Theme.onSecondaryContainer }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 44 - Ui.spacingL
                    StyledText { width: parent.width; text: row.model.title || ""; font.pixelSize: Ui.fontSizeLarge }
                    StyledText { width: parent.width; visible: text !== ""; text: row.model.subtitle || ""; color: Theme.onSurfaceVariant }
                }
            }
            StyledText {
                id: trailingText
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: row.model.trailing || ""
                color: Theme.onSurfaceVariant
                font.features: { "tnum": 1 }
            }
        }
    }

    SelectionBar { sel: tagSel; visible: tagSel.active }
    DMenu {
        id: scopeMenu
        items: {
            const out = [{ text: "My Tags", icon: !root.view.profile ? "check" : "", action: "profile:" }];
            for (const p of root.otherProfiles)
                out.push({ text: p.name + "'s Tags", icon: root.view.profile === p.id ? "check" : "", action: "profile:" + p.id });
            out.push({ text: "Shared Tags", icon: "group", toggle: true, checked: !!root.view.shared, action: "shared" });
            out.push({ separator: true });
            out.push({ text: "New Tag…", icon: "add", action: "new" });
            return out;
        }
        onTriggered: action => {
            if (action === "shared")
                Roon.setTagsView({ shared: !root.view.shared });
            else if (action === "new")
                root.newTag();
            else if (action.startsWith("profile:"))
                Roon.setTagsView({ profile: action.substring(8) });
        }
    }
    DMenu {
        id: sortMenu
        // Roon marks the chosen order with its direction: Name A to Z, the dates newest first.
        items: root.sortOptions.map(o => ({ text: o.text, action: o.key,
                                            icon: o.key !== (root.view.sort || "name") ? "" : o.key === "name" ? "arrow_upward" : "arrow_downward" }))
        onTriggered: action => Roon.setTagsView({ sort: action })
    }
}
