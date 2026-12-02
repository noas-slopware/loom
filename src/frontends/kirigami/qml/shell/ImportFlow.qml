import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's drag and drop import (import.broo:53-470). Files or folders dropped on the window: http(s) links and drops of
// only images are not an import; otherwise win_dragdrop asks "Do you want to copy these files to your Roon library?"
// with the import location picker (importlocation_picker: name, "N GB free", the offline reason; "Add location";
// "The current import location is not available. Please select another.") and "Yes, copy!" / "Cancel"; with no
// import location "Import error". Confirming sets the location (importLocationSet) and imports (importFiles). When the
// Core finds duplicates, win_import_dups lists them (importStatus.duplicates): "Import N duplicates" / "Cancel".
Item {
    id: flow
    property var window: null
    property var paths: []
    property string mode: "addingfiles"      // Roon's addingfiles / addingfolder / addingfolders
    property string picked: ""
    readonly property var loc: Roon.importLocations || ({})
    readonly property var locs: loc.items || []
    readonly property var st: Roon.importStatus || ({})
    readonly property var dups: st.duplicates || []

    function localPath(u) {
        const s = String(u);
        return s.indexOf("file://") === 0 ? decodeURIComponent(s.substring(7)) : "";
    }
    // A drop: Roon's filters, then the dialog.
    function dropped(urls) {
        const list = [];
        for (let i = 0; i < urls.length; i++) {
            const s = String(urls[i]);
            if (/^https?:\/\//i.test(s))
                continue;
            const p = localPath(s);
            if (p !== "")
                list.push(p);
        }
        if (list.length === 0)
            return;
        if (list.every(p => /\.(tif|tiff|bmp|gif|jpg|jpeg|png)$/i.test(p)))
            return;   // images only: not an import (Roon: "got drop of image files only")
        paths = list;
        const dirs = list.filter(p => !/\.[A-Za-z0-9]{1,5}$/.test(p)).length;
        mode = dirs === 0 ? "addingfiles" : (list.length === 1 ? "addingfolder" : "addingfolders");
        const cur = locs.find(l => l.current) || locs.find(l => l.online) || null;
        picked = cur ? String(cur.oid) : "";
        if (locs.length === 0)
            noLocations.open();
        else
            ask.open();
    }
    // Screenshot hooks: "ask", "dups", "empty".
    function shot(which) {
        if (which === "folders") {
            foldersDialog.open();
            return;
        }
        if (which === "empty") {
            noLocations.open();
            return;
        }
        if (which === "dups") {
            dupDialog.open();
            return;
        }
        dropped(["file:///home/user/Music/New Album/01 Track.flac", "file:///home/user/Music/New Album/02 Track.flac"]);
    }

    SheetDialog {
        id: ask
        parent: Controls.Overlay.overlay
        title: "Import"
        preferredWidth: Kirigami.Units.gridUnit * 28
        standardButtons: Kirigami.Dialog.NoButton
        readonly property var sel: flow.locs.find(l => String(l.oid) === flow.picked) || null
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: ask.close() },
            Kirigami.Action {
                text: "Yes, copy!"
                icon.name: "document-import"
                enabled: !!ask.sel && ask.sel.online !== false
                onTriggered: {
                    if (!ask.sel.current)
                        Roon.muse("importLocationSet", { oid: ask.sel.oid });
                    Roon.muse("importFiles", { paths: flow.paths, location: String(ask.sel.oid) });
                    ask.close();
                }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                Layout.bottomMargin: 0
                level: 3
                wrapMode: Text.Wrap
                text: "Do you want to copy these files to your Roon library?"
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: "If you would prefer to leave them where they are, you can <a href=\"addfolder\">Add A Folder</a>."
                onLinkActivated: { ask.close(); foldersDialog.open(); }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                text: "Copy these files to:"
                font.weight: Font.DemiBold
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: !!flow.loc.notice || (!!ask.sel && ask.sel.online === false)
                type: Kirigami.MessageType.Warning
                text: flow.loc.notice || "The current import location is not available. Please select another."
            }
            Repeater {
                model: flow.locs
                delegate: Controls.RadioDelegate {
                    id: lr
                    required property var modelData
                    Layout.fillWidth: true
                    checked: String(modelData.oid) === flow.picked
                    enabled: modelData.online !== false
                    onClicked: flow.picked = String(modelData.oid)
                    contentItem: ColumnLayout {
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: lr.modelData.name || ""; elide: Text.ElideRight; leftPadding: lr.indicator.width + lr.spacing }
                        Controls.Label {
                            Layout.fillWidth: true
                            leftPadding: lr.indicator.width + lr.spacing
                            text: lr.modelData.online === false ? (lr.modelData.offlineReason || "") : (lr.modelData.freeText || "")
                            color: lr.modelData.online === false ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                }
            }
            Controls.Button {
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                text: "Add location"
                icon.name: "list-add"
                onClicked: { ask.close(); foldersDialog.open(); }
            }
        }
    }

    Kirigami.PromptDialog {
        id: noLocations
        parent: Controls.Overlay.overlay
        title: (flow.loc.empty && flow.loc.empty.title) || "Import error"
        subtitle: (flow.loc.empty && flow.loc.empty.text) || "No import locations are available. Please add or enable one before importing."
        standardButtons: Kirigami.Dialog.Ok
        onAccepted: foldersDialog.open()   // Roon: OK opens dialog_settings_folders
    }
    // "Add A Folder", "Add location" and the import error's OK open Roon's Folders dialog (the Storage list with "Add folder").
    SettingsFoldersDialog { id: foldersDialog }

    // The existing track's file info (Roon: dialog_extended_track_info), shown by the item menu's track sheet.
    function trackInfo(t) {
        if (!t || !t.oid)
            return;
        Roon.itemMenu("track", String(t.oid), {});
        Roon.itemAction("track", String(t.oid), "fileInfo", {});
    }
    // win_import_dups.
    property var dupTicked: ({})
    Connections {
        target: Roon
        function onImportStatusChanged() {
            if (flow.dups.length > 0 && !dupDialog.opened) {
                const t = {};
                flow.dups.forEach(d => t[d.path] = true);
                flow.dupTicked = t;
                dupDialog.open();
            }
        }
    }
    SheetDialog {
        id: dupDialog
        parent: Controls.Overlay.overlay
        readonly property int n: Object.keys(flow.dupTicked).length
        title: flow.st.duplicatesTitle || "Import duplicates"
        preferredWidth: Kirigami.Units.gridUnit * 34
        standardButtons: Kirigami.Dialog.NoButton
        onRejected: Roon.muse("importDuplicatesDismiss")
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: { Roon.muse("importDuplicatesDismiss"); dupDialog.close(); } },
            Kirigami.Action {
                text: dupDialog.n === 1 ? "Import 1 duplicate" : "Import " + dupDialog.n + " duplicates"
                icon.name: "document-import"
                enabled: dupDialog.n > 0
                onTriggered: { Roon.muse("importDuplicates", { paths: Object.keys(flow.dupTicked) }); dupDialog.close(); }
            }
        ]
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                text: (flow.st.duplicatesText || "Duplicate files were found while importing.") + " " + (flow.st.duplicatesHint || "Select which files you would like to import.")
            }
            // Roon's columns: "New file name", "Existing track", "Source".
            RowLayout {
                visible: !(flow.window && flow.window.compact)
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing * 3 + Kirigami.Units.iconSizes.small
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Repeater {
                    model: (flow.st.duplicatesColumns && flow.st.duplicatesColumns.length === 3) ? flow.st.duplicatesColumns : ["New file name", "Existing track", "Source"]
                    delegate: Controls.Label {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredWidth: index === 2 ? 1 : 3
                        text: modelData
                        font.weight: Font.DemiBold
                    }
                }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            Repeater {
                model: flow.dups
                delegate: Controls.CheckDelegate {
                    id: dr
                    required property var modelData
                    readonly property var ex: modelData.existingTrack || ({})
                    Layout.fillWidth: true
                    checked: !!flow.dupTicked[modelData.path]
                    onToggled: { const t = Object.assign({}, flow.dupTicked); if (checked) t[modelData.path] = true; else delete t[modelData.path]; flow.dupTicked = t; }
                    onDoubleClicked: flow.trackInfo(dr.ex)
                    contentItem: GridLayout {
                        columns: flow.window && flow.window.compact ? 1 : 3
                        columnSpacing: Kirigami.Units.largeSpacing
                        rowSpacing: 0
                        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 3; text: dr.modelData.fileName || dr.modelData.path; elide: Text.ElideMiddle }
                        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 3; text: [dr.ex.title, dr.ex.artist].filter(x => !!x).join(" · "); elide: Text.ElideRight }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Controls.Label { Layout.fillWidth: true; text: dr.ex.contentSource || dr.ex.source || "Local"; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor }
                            Controls.ToolButton {
                                visible: !!dr.ex.oid
                                icon.name: "documentinfo"
                                text: "Track info"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                onClicked: flow.trackInfo(dr.ex)
                            }
                        }
                    }
                }
            }
        }
    }
}
