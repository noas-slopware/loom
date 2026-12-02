import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Settings > Library > "Skipped files" (component_skipped_files): Roon's help text, "Filter tracks", the menu with "Export to
// Excel" and "Refresh list", and the table of files Roon could not import with sortable columns "Reason", "Size", "Created",
// "Modified" and "Path". A row opens the path popup (popup_skipped_path_location); its menu has "Filter from same directory".
// skippedFilesLoad fills libraryMaintenance.skipped [{storage, path, reason, size, createdMs, modifiedMs}].
// "Export to Excel" is loomd's skippedFilesExport {indexes} (an .xlsx on the desktop of the Core's user; spreadsheetExport says where).
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    readonly property var lm: Roon.libraryMaintenance || ({})
    readonly property bool loaded: lm.skipped !== undefined
    readonly property var all: lm.skipped || []
    readonly property string needle: filterField.text.trim().toLowerCase()
    property string sortKey: ""
    property bool descending: false
    readonly property bool wide: width > Kirigami.Units.gridUnit * 44
    readonly property var columns: [
        { key: "reason", title: "Reason", width: 12 }, { key: "size", title: "Size", width: 6 },
        { key: "createdMs", title: "Created", width: 9 }, { key: "modifiedMs", title: "Modified", width: 9 }, { key: "path", title: "Path", width: 0 }
    ]
    readonly property var rows: {
        let list = needle === "" ? all.slice() : all.filter(r => [r.fullPath || r.path, r.reason, r.storage].join("\n").toLowerCase().indexOf(needle) >= 0);
        if (sortKey !== "") {
            const k = sortKey, numeric = k === "size" || k === "createdMs" || k === "modifiedMs";
            list.sort((a, b) => {
                // Roon's sorts (SkippedFiles.cs): Path by fullPath; the other columns by their value, then by path.
                const pk = k === "path" ? "fullPath" : k;
                let c = numeric ? (Number(a[pk]) || 0) - (Number(b[pk]) || 0) : String(a[pk] || a.path || "").localeCompare(String(b[pk] || b.path || ""));
                if (c === 0 && k !== "path")
                    c = String(a.fullPath || a.path || "").localeCompare(String(b.fullPath || b.path || ""));
                return descending ? -c : c;
            });
        }
        return list;
    }

    title: "Skipped files"
    function reload() { Roon.muse("skippedFilesLoad"); }
    function sortBy(key) {
        if (sortKey === key) descending = !descending;
        else { sortKey = key; descending = false; }
    }
    function sizeText(b) {
        if (b === null || b === undefined) return "";
        const u = ["B", "KB", "MB", "GB", "TB"];
        let v = Number(b), i = 0;
        while (v >= 1024 && i < u.length - 1) { v /= 1024; i++; }
        return (i === 0 ? String(v) : v.toFixed(v < 10 ? 1 : 0)) + " " + u[i];
    }
    function dateText(ms) { return ms > 0 ? new Date(ms).toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""; }
    function dirOf(path) { const i = String(path).lastIndexOf("/"); return i > 0 ? String(path).substring(0, i) : ""; }
    // The rows as the page shows them (after the filter and the sort), as indexes into libraryMaintenance.skipped.
    function exportTable() {
        Roon.muse("skippedFilesExport", { indexes: rows.map(r => all.indexOf(r)).filter(i => i >= 0) });
    }
    readonly property var sheet: Roon.spreadsheetExport || ({})
    Connections {
        target: Roon
        function onSpreadsheetExportChanged() {
            const s = page.sheet;
            if (s.kind !== "skippedFiles" || !s.status)
                return;
            Router.window.showPassiveNotification(s.failed ? "Could not save the skipped files." : "Saved " + (s.path || "the skipped files") + ".");
        }
    }
    // Screenshot hook: the popup of the first row.
    function shotPopup() { if (rows.length > 0) pathPopup.openFor(rows[0]); }
    function shotMenu() { rowMenu.row = rows[0]; rowMenu.popup(list, Kirigami.Units.gridUnit * 20, Kirigami.Units.gridUnit * 8); }
    Component.onCompleted: reload()

    actions: [
        Kirigami.Action {
            icon.name: "application-menu"
            text: "More"
            displayHint: Kirigami.DisplayHint.IconOnly
            Kirigami.Action { text: "Export to Excel"; icon.name: "x-office-spreadsheet"; enabled: page.rows.length > 0; onTriggered: page.exportTable() }
            Kirigami.Action { text: "Refresh list"; icon.name: "view-refresh"; onTriggered: page.reload() }
        }
    ]

    ClipHelper { id: clip }

    header: ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            text: "When you add a folder, Roon tries to import any supported audio or image file that it finds there. Files that Roon was unable to import are listed below, along with the reason for the failure. Note that this list does not include Unsupported file formats, or files that Roon wasn’t able to read due to the name of the file or the folder it’s stored in."
            linkColor: Kirigami.Theme.linkColor
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
        Controls.ToolBar {
            Layout.fillWidth: true
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            Kirigami.Theme.inherit: false
            contentItem: RowLayout {
                Kirigami.SearchField {
                    id: filterField
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.smallSpacing
                    Layout.rightMargin: Kirigami.Units.smallSpacing
                    placeholderText: "Filter tracks"
                }
            }
        }
        // The sortable column titles: aligned with the table on a wide page, a wrapping row of buttons on a phone.
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: !page.wide
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: page.columns
                delegate: Controls.Button {
                    required property var modelData
                    flat: true
                    text: modelData.title
                    icon.name: page.sortKey === modelData.key ? (page.descending ? "arrow-down" : "arrow-up") : ""
                    onClicked: page.sortBy(modelData.key)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            visible: page.wide
            spacing: Kirigami.Units.largeSpacing
            Repeater {
                model: page.columns
                delegate: Controls.AbstractButton {
                    id: colHead
                    required property var modelData
                    Layout.preferredWidth: modelData.width > 0 ? Kirigami.Units.gridUnit * modelData.width : -1
                    Layout.fillWidth: modelData.width === 0
                    onClicked: page.sortBy(modelData.key)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label { text: colHead.modelData.title; font.weight: Font.DemiBold }
                        Kirigami.Icon {
                            visible: page.sortKey === colHead.modelData.key
                            source: page.descending ? "arrow-down" : "arrow-up"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Layout.preferredWidth
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
            Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 2 }
        }
        Kirigami.Separator { Layout.fillWidth: true }
    }

    ListView {
        id: list
        currentIndex: -1
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.rows
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            // The cells start on the column titles' edge (largeSpacing); the desktop style's own padding put them 2 px right.
            leftPadding: Kirigami.Units.largeSpacing
            rightPadding: Kirigami.Units.largeSpacing
            onClicked: pathPopup.openFor(modelData)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                // A wide page: the five columns.
                RowLayout {
                    Layout.fillWidth: true
                    visible: page.wide
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 12; text: row.modelData.reason || ""; elide: Text.ElideRight }
                    Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 6; text: row.modelData.sizeText || page.sizeText(row.modelData.size); color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 9; text: row.modelData.createdText || page.dateText(row.modelData.createdMs); color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 9; text: row.modelData.modifiedText || page.dateText(row.modelData.modifiedMs); color: Kirigami.Theme.disabledTextColor }
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.fullPath || row.modelData.path || ""; elide: Text.ElideMiddle }
                }
                // A phone: the path first, the rest under it.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !page.wide
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.fullPath || row.modelData.path || ""; wrapMode: Text.WrapAnywhere; maximumLineCount: 3; elide: Text.ElideRight }
                    // The same values as the wide table's cells (loomd's sizeText / createdText / modifiedText first).
                    Controls.Label {
                        readonly property string created: row.modelData.createdText || page.dateText(row.modelData.createdMs)
                        readonly property string modified: row.modelData.modifiedText || page.dateText(row.modelData.modifiedMs)
                        Layout.fillWidth: true
                        text: [row.modelData.reason, row.modelData.sizeText || page.sizeText(row.modelData.size), created ? "Created " + created : "", modified ? "Modified " + modified : ""].filter(x => !!x).join(" · ")
                        wrapMode: Text.Wrap
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                Controls.ToolButton {
                    id: moreBtn
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: { rowMenu.row = row.modelData; rowMenu.popup(moreBtn, moreBtn.width - rowMenu.width, moreBtn.height); }
                }
            }
        }
        Controls.BusyIndicator { anchors.centerIn: parent; running: !page.loaded; visible: running }
        Controls.Label { anchors.centerIn: parent; visible: !page.loaded; text: "Loading"; anchors.verticalCenterOffset: Kirigami.Units.gridUnit * 3; color: Kirigami.Theme.disabledTextColor }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: page.loaded && page.rows.length === 0
            text: page.needle !== "" ? "Nothing matches the filter." : "Roon didn't skip any files."
        }
    }

    SheetMenu {
        id: rowMenu
        property var row: null
        Controls.MenuItem {
            text: "Filter from same directory"
            icon.name: "view-filter"
            enabled: !!rowMenu.row && page.dirOf(rowMenu.row.path) !== ""
            onTriggered: filterField.text = page.dirOf(rowMenu.row.path)
        }
    }

    // popup_skipped_path_location: the storage location, and the path split into its components.
    SheetDialog {
        id: pathPopup
        property var file: ({})
        readonly property var parts: String(file.path || "").split("/").filter(x => x !== "")
        function openFor(f) { file = f; open(); }
        title: "Path to file"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Storage location"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.fillWidth: true; text: pathPopup.file.storage || ""; wrapMode: Text.Wrap; font.weight: Font.DemiBold }
            Controls.Label { Layout.topMargin: Kirigami.Units.smallSpacing; text: "Path to file"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Flow {
                id: pathFlow
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: pathPopup.parts
                    delegate: Row {
                        required property string modelData
                        required property int index
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon { visible: index > 0; source: "go-next"; width: Kirigami.Units.iconSizes.small; height: width; color: Kirigami.Theme.disabledTextColor; anchors.verticalCenter: parent.verticalCenter }
                        Controls.Label { text: modelData; width: Math.min(implicitWidth, pathFlow.width - Kirigami.Units.gridUnit * 2); wrapMode: Text.WrapAnywhere; font.weight: index === pathPopup.parts.length - 1 ? Font.DemiBold : Font.Normal }
                    }
                }
            }
        }
    }
}
