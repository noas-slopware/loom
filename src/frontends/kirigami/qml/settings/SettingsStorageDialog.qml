import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Add storage location" / "Edit storage location": the folder (picked on the Core's own
// filesystem), "Import iTunes playlists", "Import other playlists", "Ignored paths" and the
// "Automatic rescan interval". Save sends storageAdd {entry, ignorePatterns, ignoreItunes,
// ignorePlaylists, rescanDelay, schedule}, or storageEdit {oid, ...} (with `entry` only when the
// folder changed); Cancel and every close send storageCloseBrowse.
Kirigami.Dialog {
    id: root
    // The location being edited ({oid, name, path, canEditLocation, canEditOptions, config}), or null to add.
    property var location: null
    readonly property bool editing: !!location
    readonly property var cfg: location ? location.config || ({}) : ({})
    readonly property bool canPick: !location || !!location.canEditLocation
    readonly property bool canOptions: !location || !!location.canEditOptions
    property string pickedEntry: ""
    property string pickedPath: ""
    property var patterns: []
    readonly property var intervals: [
        { text: "Only on startup", hours: 0, schedule: false }, { text: "1 hour", hours: 1, schedule: false },
        { text: "2 hours", hours: 2, schedule: false }, { text: "4 hours", hours: 4, schedule: false },
        { text: "8 hours", hours: 8, schedule: false }, { text: "12 hours", hours: 12, schedule: false },
        { text: "24 hours", hours: 24, schedule: false }, { text: "Schedule", hours: 0, schedule: true }
    ]

    title: editing ? "Edit storage location" : "Add storage location"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton

    function openAdd() {
        location = null;
        pickedEntry = "";
        pickedPath = "";
        itunes.checked = true;
        others.checked = true;
        const st = Roon.storage || ({});
        patterns = st.defaultIgnorePatterns || [];
        interval.currentIndex = 3;
        open();
    }
    function openEdit(loc) {
        location = loc;
        pickedEntry = "";
        pickedPath = loc.path || "";
        const c = loc.config || ({});
        itunes.checked = !c.ignoreItunes;
        others.checked = !c.ignorePlaylists;
        patterns = c.ignorePatterns || [];
        interval.currentIndex = c.schedule ? 7 : Math.max(0, intervals.findIndex(i => !i.schedule && i.hours === Number(c.rescanDelay)));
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
        const iv = intervals[interval.currentIndex];
        const args = { ignorePatterns: patterns, ignoreItunes: !itunes.checked, ignorePlaylists: !others.checked, rescanDelay: iv.hours, schedule: iv.schedule };
        if (editing) {
            args.oid = location.oid;
            if (pickedEntry !== "")
                args.entry = pickedEntry;
            Roon.muse("storageEdit", args);
        } else {
            args.entry = pickedEntry;
            Roon.muse("storageAdd", args);
        }
        root.close();
    }
    onClosed: Roon.muse("storageCloseBrowse")

    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.editing ? true : root.pickedEntry !== ""
            onTriggered: root.save()
        }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 28
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Roon will scan this folder, and any supported files it finds will be added to your library. It will also monitor this folder for future imports."
        }
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormButtonDelegate {
                text: "Folder"
                description: root.pickedPath !== "" ? root.pickedPath : "Choose a folder on the machine that runs your Roon Core."
                icon.name: "folder"
                enabled: root.canPick
                onClicked: picker.open()
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                id: itunes
                enabled: root.canOptions
                text: "Import iTunes playlists"
                description: "If an iTunes XML is found in this folder, Roon will import any iTunes playlists into your library."
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                id: others
                enabled: root.canOptions
                text: "Import other playlists"
                description: "Roon will import M3U playlists it finds in this folder."
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormComboBoxDelegate {
                id: interval
                enabled: root.canOptions
                text: "Automatic rescan interval"
                description: currentIndex === 7 ? "Only rescan during scheduled background work."
                             : "Any changes reported by this folder will automatically be reflected in Roon. This setting will determine how often the folder will also be rescanned for changes."
                model: root.intervals
                textRole: "text"
            }
            FormCard.FormDelegateSeparator {}
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Ignored paths"; Layout.fillWidth: true }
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
                                closable: root.canOptions
                                onRemoved: root.patterns = root.patterns.filter(p => p !== modelData)
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        enabled: root.canOptions
                        Controls.TextField {
                            id: patternField
                            Layout.fillWidth: true
                            placeholderText: "Add a pattern (separate several with ;)"
                            inputMethodHints: Qt.ImhNoAutoUppercase
                            onAccepted: root.addPattern()
                        }
                        Controls.Button {
                            text: "Add a pattern"
                            icon.name: "list-add"
                            display: root.width > Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                            enabled: patternField.text.trim() !== ""
                            onClicked: root.addPattern()
                        }
                    }
                }
            }
        }
    }

    StorageFolderPicker {
        id: picker
        onChosen: (entry, path) => { root.pickedEntry = entry; root.pickedPath = path; }
        onAddShareRequested: share.open()
    }
    StorageShareDialog { id: share }
}
