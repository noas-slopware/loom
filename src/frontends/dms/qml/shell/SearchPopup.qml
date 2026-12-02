import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's popup_search (topbar.broo:705): the autocomplete popup under the top bar. Empty text lists the recent
// searches, typing lists the suggestions (a spinner line while they load, "No results found" when there are none),
// "See all results" opens the Search page. Up / Down move the highlight (it starts on none), Enter opens the
// highlighted row or runs the search, the X clears the text, Esc or a click outside closes it.
// Calls: searchSuggest {terms} (after a debounce), searchSuggestClear, addRecentSearch.
Popup {
    id: root
    signal openSearch(string terms)
    signal openItem(var item)

    readonly property var sug: Roon.searchSuggest || ({})
    readonly property string typed: field.text.trim()
    readonly property var sugRows: sug.terms === typed ? (sug.rows || []).map(r => Object.assign({}, r, {
        kind: r.kind || r.suggestKind, title: r.title || r.name || "", subtitle: r.subtitle || (r.suggestKind === "album" ? r.artist : "") || "" })) : []
    readonly property var recents: Array.prototype.slice.call(Roon.recentSearches || []).slice(0, 8)
    readonly property var rows: typed === "" ? recents : sugRows

    function begin() {
        field.text = "";
        list.currentIndex = -1;
        open();
        field.focusAndSelect();
    }
    function hookType(t) { field.text = t; Roon.muse("searchSuggest", { terms: t.trim() }); }
    function submit() {
        if (typed === "") return;
        const t = typed;
        close();
        Roon.addRecentSearch({ kind: "query", title: t });
        root.openSearch(t);
    }
    function pick(r) {
        if (!r) return;
        const kind = r.kind || r.suggestKind;
        if (kind === "text" || kind === "query") {
            const t = r.title;
            close();
            Roon.addRecentSearch({ kind: "query", title: t });
            root.openSearch(t);
            return;
        }
        const recorded = typed !== "";   // the rows under an empty field already are recents
        close();
        if (recorded) Roon.addRecentSearch(r);
        root.openItem(r);
    }
    function moveBy(d) { list.currentIndex = Math.max(-1, Math.min(rows.length - 1, list.currentIndex + d)); }
    function iconFor(r) {
        const k = r.kind || r.suggestKind;
        return k === "text" || k === "query" ? (typed === "" ? "history" : "search") : k === "tag" ? "sell" : k === "genre" ? "category" : k === "artist" || k === "composer" ? "person" : k === "work" ? "piano" : k === "playlist" ? "queue_music" : k === "station" ? "radio" : "album";
    }

    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: Ui.spacingS
    width: Math.min(640, (parent ? parent.width : 640) - Ui.spacingXL * 2)
    x: parent ? (parent.width - width) / 2 : 0
    y: Ui.compact ? Ui.spacingM : 72
    height: Math.min(col.implicitHeight + padding * 2, (parent ? parent.height : 600) - y - Ui.spacingL)
    background: Rectangle { radius: Theme.radius("xl"); color: Theme.surfaceContainerHigh; border.width: 1; border.color: Theme.outlineVariant }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }
    onClosed: { debounce.stop(); Roon.muse("searchSuggestClear"); }
    Timer { id: debounce; interval: 250; onTriggered: if (root.typed !== "") Roon.muse("searchSuggest", { terms: root.typed }) }

    contentItem: Column {
        id: col
        spacing: Ui.spacingXS
        DTextField {
            id: field
            width: parent.width
            placeholder: "Search"
            onEdited: { list.currentIndex = -1; if (root.typed !== "") debounce.restart(); else { debounce.stop(); Roon.muse("searchSuggestClear"); } }
            onAccepted: { if (list.currentIndex >= 0) root.pick(root.rows[list.currentIndex]); else root.submit(); }
            Keys.onDownPressed: root.moveBy(1)
            Keys.onUpPressed: root.moveBy(-1)
            DIconButton {
                visible: field.text !== ""
                anchors.right: parent.right; anchors.rightMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter
                icon: "close"; tooltip: "Clear"
                onClicked: { field.text = ""; list.currentIndex = -1; Roon.muse("searchSuggestClear"); field.focusAndSelect(); }
            }
        }
        StyledText {
            visible: root.typed !== "" && !!root.sug.notice
            width: parent.width; padding: Ui.spacingM
            text: root.sug.notice || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
        }
        LoadingState { compact: true; visible: root.typed !== "" && root.rows.length === 0 && (!!root.sug.loading || root.sug.terms !== root.typed); width: parent.width; text: "Searching…" }
        EmptyState { compact: true; visible: root.typed !== "" && root.rows.length === 0 && !root.sug.loading && root.sug.terms === root.typed; width: parent.width; icon: "search_off"; text: "No results found" }
        StyledText {
            visible: root.typed === "" && root.rows.length > 0
            width: parent.width; leftPadding: Ui.spacingM; topPadding: Ui.spacingXS
            text: "Recent searches"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall
        }
        ListView {
            id: list
            width: parent.width
            height: Math.min(contentHeight, 52 * 8)
            interactive: contentHeight > height
            clip: true
            model: root.rows
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                id: sr
                required property var modelData
                required property int index
                width: list.width
                height: 52
                Rectangle { anchors.fill: parent; radius: Theme.radius("m"); color: list.currentIndex === sr.index ? Theme.secondaryContainer : "transparent" }
                StateLayer { radius: Theme.radius("m"); hovered: rowMouse.containsMouse; pressed: rowMouse.pressed }
                Item {
                    id: lead
                    x: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter
                    width: 36; height: 36
                    DIcon { visible: !sr.modelData.image; anchors.centerIn: parent; name: root.iconFor(sr.modelData) }
                    CoverArt {
                        visible: !!sr.modelData.image
                        anchors.fill: parent
                        requestSize: 72
                        circle: (sr.modelData.kind || sr.modelData.suggestKind) === "artist"
                        radius: Theme.radius("xs")
                        imageKey: sr.modelData.image || ""
                        placeholderIcon: root.iconFor(sr.modelData)
                    }
                }
                Column {
                    anchors.left: lead.right; anchors.leftMargin: Ui.spacingM
                    anchors.right: parent.right; anchors.rightMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: sr.modelData.title || "" }
                    StyledText { width: parent.width; visible: text !== ""; text: sr.modelData.subtitle || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.pick(sr.modelData) }
            }
        }
        Item {
            visible: root.typed !== ""
            width: parent.width; height: 48
            StateLayer { radius: Theme.radius("m"); hovered: allMouse.containsMouse; pressed: allMouse.pressed }
            StyledText { anchors.centerIn: parent; text: "See all results"; color: Theme.primary; font.weight: Ui.fontWeightMedium }
            MouseArea { id: allMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.submit() }
        }
    }
}
