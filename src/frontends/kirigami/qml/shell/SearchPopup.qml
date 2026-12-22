import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's search popup under the top bar (popup_search, topbar.broo:705-1100): a text field; while it is empty the
// recent searches, while typing the autocomplete (searchSuggest: a spinner while it runs, "No results found", the
// suggestions) and a "See all results" row that opens the search page. UP / DOWN move the highlight (it starts on
// none), Enter opens the highlighted row or runs the search, Esc or a click outside closes, the clear button empties
// the field. Phones use the Search page instead (Roon's phone layout has the field in the bar).
Controls.Popup {
    id: pop
    property var window: null
    parent: Controls.Overlay.overlay
    x: parent ? parent.width - width - Kirigami.Units.gridUnit * 2 : 0
    y: window && window.pageStack.globalToolBar ? window.pageStack.globalToolBar.preferredHeight + Kirigami.Units.smallSpacing : Kirigami.Units.gridUnit * 3
    width: Math.min(Kirigami.Units.gridUnit * 28, parent ? parent.width - Kirigami.Units.gridUnit * 2 : 400)
    height: Math.min(implicitHeight, parent ? parent.height - y - Kirigami.Units.gridUnit : 600)
    modal: true
    dim: false
    focus: true
    padding: 0
    closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside

    readonly property var sug: Roon.searchSuggest || ({})
    readonly property string text: field.text.trim()
    // The rows the keys walk through: recents (empty field) or suggestions, then "See all results" while typing.
    readonly property var rows: text === "" ? (Roon.recentSearches || []) : (sug.terms === text ? (sug.rows || []) : [])
    readonly property int rowCount: rows.length + (text !== "" ? 1 : 0)
    property int cursor: -1

    function openAt() {
        field.text = "";
        cursor = -1;
        Roon.loadRecentSearches();
        open();
        field.forceActiveFocus();
    }
    onOpened: field.forceActiveFocus()
    // Screenshot hook: type into the field.
    function setText(t) { field.text = t; }
    onClosed: Roon.muse("searchSuggestClear")

    function seeAll() {
        const t = text;
        close();
        if (t !== "")
            Roon.addRecentSearch({ kind: "query", title: t });
        window.openSearch(t, "");
    }
    function activate(i) {
        if (i < 0 || i >= rows.length) {
            seeAll();
            return;
        }
        const r = rows[i];
        const kind = r.kind || r.suggestKind || "text";
        if (kind === "text" || kind === "query") {
            field.text = r.title || "";
            seeAll();
            return;
        }
        close();
        if (text !== "")
            Roon.addRecentSearch(r);
        const w = window;
        switch (kind) {
        case "artist": case "composer": if (r.key) w.openArtist(r.key); break;
        case "album": if (r.key) w.openAlbum(r.key); break;
        case "work": if (r.key) w.openWork(r.key); break;
        case "track": if (r.albumKey) w.openAlbum(r.albumKey, r.key); break;
        case "playlist": if (r.oid) w.openPlaylist(r.oid); break;
        case "genre": if (r.title) w.openGenre(r.title); break;
        case "tag": if (r.key) w.openTag(r.key); else w.showPage("tags"); break;
        case "station": Roon.activateRow(r); break;
        }
    }

    Timer { id: debounce; interval: 250; onTriggered: Roon.muse("searchSuggest", { terms: field.text.trim() }) }

    background: Kirigami.ShadowedRectangle {
        color: Kirigami.Theme.backgroundColor
        radius: Kirigami.Units.cornerRadius
        border.width: 1
        border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
        shadow.size: Kirigami.Units.gridUnit
        shadow.color: Qt.rgba(0, 0, 0, 0.2)
        shadow.yOffset: 2
    }

    contentItem: ColumnLayout {
        spacing: 0
        Kirigami.SearchField {
            id: field
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            placeholderText: "Search"
            autoAccept: false
            onTextChanged: {
                pop.cursor = -1;
                if (text.trim() === "") {
                    debounce.stop();
                    Roon.muse("searchSuggestClear");
                } else {
                    debounce.restart();
                }
            }
            onAccepted: pop.activate(pop.cursor >= 0 ? pop.cursor : pop.rows.length)
            Keys.onUpPressed: pop.cursor = Math.max(-1, pop.cursor - 1)
            Keys.onDownPressed: pop.cursor = Math.min(pop.rowCount - 1, pop.cursor + 1)
            Keys.onEscapePressed: pop.close()
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(listCol.implicitHeight, Kirigami.Units.gridUnit * 24)
            contentWidth: availableWidth
            ColumnLayout {
                id: listCol
                width: parent.width
                spacing: 0
                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.smallSpacing
                    visible: pop.text !== "" && (pop.sug.state === "Timeout" || pop.sug.state === "Error")
                    type: Kirigami.MessageType.Information
                    text: pop.sug.notice || "Can't connect to Roon Search. Library results only."
                }
                Kirigami.ListSectionHeader {
                    Layout.fillWidth: true
                    visible: pop.text === "" && pop.rows.length > 0
                    text: "Recent"
                }
                Repeater {
                    model: pop.rows
                    delegate: Controls.ItemDelegate {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property string kind: modelData.kind || modelData.suggestKind || "text"
                        Layout.fillWidth: true
                        highlighted: pop.cursor === index
                        onClicked: pop.activate(index)
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            Kirigami.Icon {
                                visible: row.kind === "text" || row.kind === "query"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                source: pop.text === "" ? "document-open-recent" : "edit-find"
                            }
                            PersonAvatar {
                                visible: row.kind === "artist" || row.kind === "composer"
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                                Layout.preferredHeight: Layout.preferredWidth
                                name: row.modelData.title || ""
                                imageKey: row.modelData.image || ""
                                requestSize: 96
                            }
                            CoverImage {
                                visible: ["text", "query", "artist", "composer"].indexOf(row.kind) < 0
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: row.modelData.image || ""
                                requestSize: 96
                                fallbackIcon: row.kind === "track" ? "audio-x-generic" : row.kind === "station" ? "radio" : "media-optical-audio"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label { Layout.fillWidth: true; text: row.modelData.title || ""; elide: Text.ElideRight }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: row.kind === "text" || row.kind === "query" ? ""
                                          : [row.modelData.label || (row.kind.charAt(0).toUpperCase() + row.kind.slice(1)), row.modelData.subtitle].filter(x => !!x).join(" · ")
                                    elide: Text.ElideRight
                                    font: Ui.smallFont
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }
                        }
                    }
                }
                Controls.BusyIndicator {
                    Layout.alignment: Qt.AlignHCenter
                    visible: pop.text !== "" && (!!pop.sug.loading || pop.sug.terms !== pop.text)
                    running: visible && pop.opened   // stops before the popup leaves the window, see SheetDialog
                }
                Controls.Label {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    visible: pop.text !== "" && !pop.sug.loading && pop.sug.terms === pop.text && pop.rows.length === 0
                    text: "No results found"
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.ItemDelegate {
                    Layout.fillWidth: true
                    visible: pop.text !== ""
                    highlighted: pop.cursor === pop.rows.length
                    icon.name: "edit-find"
                    text: "See all results"
                    font.weight: Font.DemiBold
                    onClicked: pop.seeAll()
                }
            }
        }
    }
}
