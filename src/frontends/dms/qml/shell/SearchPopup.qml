import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The header's search field with Roon's popup_search under it (topbar.broo:705). Empty text lists the recent searches,
// typing lists the suggestions (a spinner line while they load, "No results found" when there are none), "See all results"
// opens the Search page. The list takes no focus: Up / Down in the field move the highlight (it starts on none), Enter opens
// the highlighted row or runs the search, Escape closes the list and then leaves the field.
// Calls: searchSuggest {terms} (after a debounce), searchSuggestClear, addRecentSearch.
FocusScope {
    id: root
    signal openSearch(string terms)
    signal openItem(var item)
    signal leave

    readonly property var sug: Roon.searchSuggest || ({})
    readonly property string typed: field.text.trim()
    readonly property var sugRows: sug.terms === typed ? (sug.rows || []).map(r => Object.assign({}, r, {
        kind: r.kind || r.suggestKind, title: r.title || r.name || "", subtitle: r.subtitle || (r.suggestKind === "album" ? r.artist : "") || "" })) : []
    readonly property var recents: Array.prototype.slice.call(Roon.recentSearches || []).slice(0, 8)
    readonly property var rows: typed === "" ? recents : sugRows

    // Closed by Escape, a pick or a press outside, until the text changes or the field is entered again.
    property bool dismissed: false
    readonly property bool wanted: field.inputFocused && visible && !dismissed && (typed !== "" || recents.length > 0)
    onWantedChanged: if (wanted) popup.open(); else popup.close()
    readonly property bool entered: field.inputFocused
    onEnteredChanged: { dismissed = false; list.currentIndex = -1; if (!entered) { debounce.stop(); Roon.muse("searchSuggestClear"); } }

    implicitHeight: field.height
    height: implicitHeight

    function begin() {
        field.forceActiveFocus();
        field.selectAll();
        dismissed = false;
    }
    function hookType(t) { field.text = t; Roon.muse("searchSuggest", { terms: t.trim() }); }
    function finish() { dismissed = true; field.text = ""; root.leave(); }
    function submit() {
        if (typed === "") return;
        const t = typed;
        finish();
        Roon.addRecentSearch({ kind: "query", title: t });
        root.openSearch(t);
    }
    function pick(r) {
        if (!r) return;
        const kind = r.kind || r.suggestKind;
        if (kind === "text" || kind === "query") {
            const t = r.title;
            finish();
            Roon.addRecentSearch({ kind: "query", title: t });
            root.openSearch(t);
            return;
        }
        const recorded = typed !== "";   // the rows under an empty field already are recents
        finish();
        if (recorded) Roon.addRecentSearch(r);
        root.openItem(r);
    }
    function moveBy(d) { list.currentIndex = Math.max(-1, Math.min(rows.length - 1, list.currentIndex + d)); }
    function iconFor(r) {
        const k = r.kind || r.suggestKind;
        return k === "text" || k === "query" ? (typed === "" ? "history" : "search") : k === "tag" ? "sell" : k === "genre" ? "category" : k === "artist" || k === "composer" ? "person" : k === "work" ? "piano" : k === "playlist" ? "queue_music" : k === "station" ? "radio" : "album";
    }

    Timer { id: debounce; interval: 250; onTriggered: if (root.typed !== "") Roon.muse("searchSuggest", { terms: root.typed }) }

    DSearchField {
        id: field
        width: parent.width
        height: Style.buttonHeightS
        focus: true
        placeholderText: "Search"
        Accessible.name: "Search"
        onTextEdited: { root.dismissed = false; list.currentIndex = -1; if (root.typed !== "") debounce.restart(); else { debounce.stop(); Roon.muse("searchSuggestClear"); } }
        onAccepted: { if (popup.visible && list.currentIndex >= 0) root.pick(root.rows[list.currentIndex]); else root.submit(); }
        Keys.onDownPressed: { root.dismissed = false; root.moveBy(1); }
        Keys.onUpPressed: root.moveBy(-1)
        Keys.onEscapePressed: { if (popup.visible) root.dismissed = true; else root.finish(); }
    }
    LoomPopup {
        id: popup
        parent: field
        focus: false
        sheet: false
        closePolicy: Popup.CloseOnPressOutsideParent
        onClosed: if (root.wanted) root.dismissed = true
        padding: Style.spacingS
        width: Math.max(field.width, 400)
        x: (field.width - width) / 2
        y: field.height + Style.spacingXS
        contentItem: Column {
            id: col
            spacing: Style.spacingXS
            LineText {
                visible: root.typed !== "" && !!root.sug.notice
                width: parent.width; padding: Style.spacingM
                text: root.sug.notice || ""; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
            }
            LoadingState { compact: true; visible: root.typed !== "" && root.rows.length === 0 && (!!root.sug.loading || root.sug.terms !== root.typed); width: parent.width; text: "Searching…" }
            EmptyState { compact: true; visible: root.typed !== "" && root.rows.length === 0 && !root.sug.loading && root.sug.terms === root.typed; width: parent.width; icon: "search_off"; text: "No results found" }
            LineText {
                visible: root.typed === "" && root.rows.length > 0
                width: parent.width; leftPadding: Style.spacingM; topPadding: Style.spacingXS
                text: "Recent searches"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
            }
            DListView {
                id: list
                width: parent.width
                height: Math.min(contentHeight, 52 * 8)
                interactive: contentHeight > height
                clip: true
                model: root.rows
                currentIndex: -1
                delegate: Item {
                    id: sr
                    required property var modelData
                    required property int index
                    width: list.width
                    height: 52
                    Rectangle { anchors.fill: parent; radius: Style.cornerRadiusM; color: list.currentIndex === sr.index ? Style.secondaryContainer : "transparent" }
                    Item {
                        id: lead
                        x: Style.spacingM; anchors.verticalCenter: parent.verticalCenter
                        width: 36; height: 36
                        DIcon { size: Style.iconSize; color: Style.onSurfaceVariant; visible: !sr.modelData.image; anchors.centerIn: parent; name: root.iconFor(sr.modelData) }
                        CoverArt {
                            visible: !!sr.modelData.image
                            anchors.fill: parent
                            requestSize: 72
                            circle: (sr.modelData.kind || sr.modelData.suggestKind) === "artist"
                            radius: Style.cornerRadiusXS
                            imageKey: sr.modelData.image || ""
                            placeholderIcon: root.iconFor(sr.modelData)
                        }
                    }
                    Column {
                        anchors.left: lead.right; anchors.leftMargin: Style.spacingM
                        anchors.right: parent.right; anchors.rightMargin: Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: sr.modelData.title || "" }
                        LineText { width: parent.width; visible: text !== ""; text: sr.modelData.subtitle || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    }
                    StateLayer { id: rowMouse; cornerRadius: Style.cornerRadiusM; anchors.fill: parent; onClicked: root.pick(sr.modelData) }
                }
            }
            Item {
                visible: root.typed !== ""
                width: parent.width; height: 48
                LineText { anchors.centerIn: parent; text: "See all results"; color: Style.primary; font.weight: Style.fontWeightMedium }
                StateLayer { id: allMouse; cornerRadius: Style.cornerRadiusM; anchors.fill: parent; onClicked: root.submit() }
            }
            }
        }
}
