import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's `dialog_edit_location` (add and edit a storage location). Sections: "Folder" (what Roon does with it, and
// the folder chooser, only when adding or when the location's folder can change), "Options" (when the options can
// change): "Import iTunes playlists", "Import other playlists", "Ignored paths", and for network shares only
// "Automatic rescan interval" and "Schedule". Add / Save sends storageAdd {entry, ignorePatterns, ignoreItunes,
// ignorePlaylists, rescanDelay, schedule}, or storageEdit {oid, ...} (with `entry` only when the folder changed);
// rescanDelay and schedule go out for network shares only. loomd answers a failure with a `message`: the dialog shows
// it as Roon's error banner and stays open; it closes when the storage list changes. Every close sends
// storageCloseBrowse.
SheetDialog {
    id: root
    // The location being edited ({oid, name, type, path, canEditLocation, canEditOptions, config}), or null to add.
    property var location: null
    readonly property bool editing: !!location
    readonly property var cfg: location ? location.config || ({}) : ({})
    readonly property bool canPick: !location || !!location.canEditLocation
    readonly property bool canOptions: !location || !!location.canEditOptions
    // Network shares: the location being edited is one, or the folder just picked is on a share drive.
    readonly property bool isShare: (location ? location.type === "CIFSShare" : false) || pickedDriveType === 1
    property string pickedEntry: ""
    property string pickedPath: ""
    property int pickedDriveType: 0
    property var patterns: []
    property string error: ""
    property bool pending: false
    readonly property var intervals: [
        { text: "Only on startup", hours: 0 }, { text: "1 hour", hours: 1 }, { text: "2 hours", hours: 2 },
        { text: "4 hours", hours: 4 }, { text: "8 hours", hours: 8 }, { text: "12 hours", hours: 12 }, { text: "24 hours", hours: 24 }
    ]
    // How many patterns the text typed so far would add.
    readonly property int typedCount: patternField.text.split(";").map(s => s.trim()).filter(s => s !== "").length
    // loomd's wording of the storage errors -> Roon's.
    readonly property var errorTexts: ({
        "This folder has already been added.": "This folder has already been added.",
        "Invalid path specified.": "Invalid path specified",
        "Network error: please check your connection.": "Network error: Please check your connection",
        "Network time out: please check your connection.": "Network time out: Please check your connection"
    })

    title: editing ? "Edit storage location" : "Add storage location"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton

    function openAdd() {
        location = null;
        pickedEntry = "";
        pickedPath = "";
        pickedDriveType = 0;
        itunes.checked = true;
        others.checked = true;
        schedule.checked = false;
        const st = Roon.storage || ({});
        patterns = st.defaultIgnorePatterns || [];
        interval.currentIndex = 3;
        error = "";
        pending = false;
        open();
    }
    function openEdit(loc) {
        location = loc;
        pickedEntry = "";
        pickedPath = loc.path || "";
        pickedDriveType = 0;
        const c = loc.config || ({});
        itunes.checked = !c.ignoreItunes;
        others.checked = !c.ignorePlaylists;
        schedule.checked = !!c.schedule;
        patterns = c.ignorePatterns || [];
        interval.currentIndex = Math.max(0, intervals.findIndex(i => i.hours === Number(c.rescanDelay)));
        error = "";
        pending = false;
        open();
    }
    function openPicker() { picker.open(); }
    function addPattern() {
        const parts = patternField.text.split(";").map(s => s.trim()).filter(s => s !== "" && patterns.indexOf(s) < 0);
        if (parts.length)
            patterns = patterns.concat(parts);
        patternField.text = "";
    }
    function save() {
        if (patternField.text.trim() !== "")
            addPattern();
        const args = { ignorePatterns: patterns, ignoreItunes: !itunes.checked, ignorePlaylists: !others.checked };
        if (isShare) {
            args.rescanDelay = intervals[interval.currentIndex].hours;
            args.schedule = schedule.checked;
        }
        error = "";
        waitSeq = Number((Roon.callResult || {}).seq) || 0;
        pending = true;
        if (editing) {
            args.oid = location.oid;
            if (pickedEntry !== "")
                args.entry = pickedEntry;
            Roon.muse("storageEdit", args);
        } else {
            args.entry = pickedEntry;
            Roon.muse("storageAdd", args);
        }
    }
    onClosed: Roon.muse("storageCloseBrowse")

    // Roon's "Backup in progress. Please save after backup is complete." while a backup destination has a progress state.
    function backupBusy() {
        if ((Roon.libraryStatus || ({})).backupInProgress)
            return true;
        const list = (Roon.backups || ({})).schedules || [];
        for (let i = 0; i < list.length; i++)
            if (list[i].status && list[i].status.state)
                return true;
        return false;
    }
    readonly property bool backupRunning: backupBusy()
    // Waiting for the Core's answer: callResult {call: storageAdd | storageEdit, seq, ok, text} (Roon's banner texts).
    property int waitSeq: 0
    Connections {
        target: Roon
        function onCallResultChanged() {
            const r = Roon.callResult || ({});
            if (!root.pending || (r.call !== "storageAdd" && r.call !== "storageEdit") || (Number(r.seq) || 0) <= root.waitSeq)
                return;
            root.pending = false;
            if (r.ok)
                root.close();
            else
                root.error = r.text || "There was an Unexpected error: " + (r.status || "");
        }
        function onMessage(text) {
            if (root.pending)
                root.error = root.errorTexts[text] || ("There was an Unexpected error: " + text);
        }
        function onStorageChanged() {
            if (!root.pending)
                return;
            root.pending = false;
            if (root.error === "")
                root.close();
        }
    }

    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.editing ? "Save" : "Add"
            icon.name: root.editing ? "document-save" : "list-add"
            enabled: !root.pending && (root.editing ? true : root.pickedEntry !== "")
            onTriggered: root.save()
        }
    ]

    ColumnLayout {
        spacing: 0
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.error !== ""
            type: Kirigami.MessageType.Error
            text: root.error
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.backupRunning
            type: Kirigami.MessageType.Warning
            text: "Backup in progress. Please save after backup is complete."
        }

        FormCard.FormHeader { title: "Folder"; visible: root.canPick }
        FormCard.FormCard {
            visible: root.canPick
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormSectionText {
                text: "Roon will scan this folder, and any supported files it finds will be added to your library. It will also monitor this folder for future imports."
            }
            FormCard.FormButtonDelegate {
                text: root.pickedPath !== "" ? root.pickedPath : "Choose folder"
                description: root.pickedPath !== "" ? "Folder" : "Choose a folder on the machine that runs your Roon Core."
                icon.name: "folder"
                onClicked: picker.open()
            }
        }

        FormCard.FormHeader { title: "Options"; visible: root.canOptions }
        FormCard.FormCard {
            visible: root.canOptions
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormSwitchDelegate {
                id: itunes
                text: "Import iTunes playlists"
                description: "If an iTunes XML is found in this folder, Roon will import any iTunes playlists into your library."
            }
            FormCard.FormLinkDelegate {
                text: "Learn more"
                url: "http://go.roonlabs.com/Roon/kbitunes"
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                id: others
                text: "Import other playlists"
                description: "If any M3U files are found in this folder, Roon will import them into your library."
            }
            FormCard.FormLinkDelegate {
                text: "Learn more"
                url: "http://go.roonlabs.com/Roon/kbplaylist"
            }
            FormCard.FormDelegateSeparator { visible: root.isShare }
            FormCard.FormComboBoxDelegate {
                id: interval
                visible: root.isShare
                text: "Automatic rescan interval"
                description: "Any changes reported by this folder will automatically be reflected in Roon. This setting will determine how often the folder will also be rescanned for changes."
                model: root.intervals
                textRole: "text"
            }
            FormCard.FormDelegateSeparator { visible: root.isShare }
            FormCard.FormSwitchDelegate {
                id: schedule
                visible: root.isShare
                text: "Schedule"
                description: "Only rescan during scheduled background work."
            }
            FormCard.FormLinkDelegate {
                visible: root.isShare
                text: "Learn more"
                url: "http://go.roonlabs.com/Roon/Help_BackgroundWork"
            }
            FormCard.FormDelegateSeparator {}
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Ignored paths"; Layout.fillWidth: true; font.weight: Font.DemiBold }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: "Folders matching any of these patterns will be skipped when Roon scans."
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: root.patterns
                            delegate: Kirigami.Chip {
                                required property string modelData
                                text: modelData
                                checkable: false
                                closable: true
                                onRemoved: root.patterns = root.patterns.filter(p => p !== modelData)
                            }
                        }
                    }
                    Controls.TextField {
                        id: patternField
                        Layout.fillWidth: true
                        placeholderText: "Add a pattern"
                        inputMethodHints: Qt.ImhNoAutoUppercase
                        onAccepted: root.addPattern()
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        text: root.typedCount > 1 ? "Enter adds " + root.typedCount + " patterns." : "Press Enter to add. Separate several with a semi-colon ( ; )"
                    }
                }
            }
        }
    }

    StorageFolderPicker {
        id: picker
        onChosen: (entry, path, driveType) => { root.pickedEntry = entry; root.pickedPath = path; root.pickedDriveType = driveType; }
    }
}
