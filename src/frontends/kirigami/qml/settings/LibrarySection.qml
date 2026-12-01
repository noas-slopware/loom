import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Library: library maintenance (counts, Clean up library), skipped files, background
// audio analysis speed and the import settings. maintenanceLoad / importSettingsLoad / skippedFilesLoad
// fill libraryMaintenance; changes go out as libraryCleanUp, analysisSet and importSettingsSet.
ColumnLayout {
    id: root
    readonly property var lm: Roon.libraryMaintenance || ({})
    readonly property var counts: lm.counts || ({})
    readonly property var an: lm.analysis || ({})
    readonly property var imp: lm.import || ({})
    readonly property var skipped: lm.skipped || []
    readonly property int junk: (counts.deleted || 0) + (counts.unconfigured || 0) + (counts.disabled || 0)
    readonly property var speeds: ["Off", "Normal", "Fast", "Scheduled"]
    spacing: 0

    Component.onCompleted: {
        Roon.muse("maintenanceLoad");
        Roon.muse("importSettingsLoad");
    }
    function n(v, one, many) { return v === 1 ? one : many.replace("N", String(v)); }
    // Import settings Roon shows as switches (LibrarySettingsInfo members that are booleans).
    readonly property var importSwitches: Object.keys(imp).filter(k => typeof imp[k] === "boolean")
    function nice(k) { return k.replace(/([a-z])([A-Z])/g, "$1 $2"); }

    FormCard.FormHeader { title: "Library maintenance" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: root.counts.total !== undefined ? root.counts.available + " of " + root.counts.total + " files available" : "Loading…"
            description: "Clean up stale data in your library database."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.deleted || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.deleted || 0) > 0
            text: root.n(root.counts.deleted, "Clean up 1 deleted file", "Clean up N deleted files")
            textItem.wrapMode: Text.Wrap
            description: "These files have been deleted via Roon, from the filesystem, or removed from a streaming service."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.unconfigured || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.unconfigured || 0) > 0
            text: root.n(root.counts.unconfigured, "Clean up 1 file that is not associated with a storage location", "Clean up N files that are not associated with a storage location")
            textItem.wrapMode: Text.Wrap
            description: "These files are unavailable because the storage location that they were associated with no longer exists."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.disabled || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.disabled || 0) > 0
            text: "Clean up " + root.counts.disabled + " files that are associated with disabled storage locations"
            textItem.wrapMode: Text.Wrap
            description: "These files are unavailable because the storage location or account that they were associated with is disabled."
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Clean up library"
            icon.name: "edit-clear-all"
            enabled: root.junk > 0
            onClicked: cleanConfirm.open()
        }
    }

    FormCard.FormHeader { title: "Skipped files" }
    FormCard.FormCard {
        FormCard.FormTextDelegate { text: "Skipped files"; description: "See a list of files that Roon skipped while importing." }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Show skipped files"
            icon.name: "view-list-details"
            onClicked: { Roon.muse("skippedFilesLoad"); skippedDialog.open(); }
        }
    }

    FormCard.FormHeader { title: "Background audio analysis speed"; visible: !!root.an.supported }
    FormCard.FormCard {
        visible: !!root.an.supported
        FormCard.FormSectionText {
            text: "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays."
        }
        FormCard.FormComboBoxDelegate {
            text: "Background audio analysis speed"
            model: root.speeds.map(s => s === "Fast" && root.an.parallel ? "Fast (" + root.an.parallel + " cores)" : s)
            currentIndex: Math.max(0, root.speeds.indexOf(root.an.speed))
            onActivated: index => Roon.muse("analysisSet", { speed: root.speeds[index] })
        }
        FormCard.FormDelegateSeparator { visible: !!root.an.parallelSupported && root.an.speed === "Fast" }
        FormCard.FormSpinBoxDelegate {
            visible: !!root.an.parallelSupported && root.an.speed === "Fast"
            label: "Cores for fast analysis"
            from: 1
            to: root.an.parallelMax || 1
            value: root.an.parallel || 1
            onValueChanged: if (value !== root.an.parallel) Roon.muse("analysisSet", { speed: "Fast", parallel: value })
        }
        FormCard.FormDelegateSeparator { visible: !!root.an.onDemandSupported }
        FormCard.FormSwitchDelegate {
            visible: !!root.an.onDemandSupported
            text: "On-demand audio analysis"
            description: "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand. Turning this off may cause crossfade, volume leveling and waveform displays to stop working."
            checked: !!root.an.onDemand
            onToggled: Roon.muse("analysisSet", { onDemand: checked })
        }
        FormCard.FormDelegateSeparator { visible: root.an.speed === "Scheduled" }
        FormCard.FormTextDelegate {
            visible: root.an.speed === "Scheduled"
            text: root.an.scheduleDisabled ? "Unscheduled" : "Background Work"
            description: root.an.scheduleDisabled ? "Analysis can happen at any time, including during playback."
                : "Schedule library metadata updates and system maintenance: " + root.clock(root.an.scheduleStart) + " to " + root.clock(root.an.scheduleEnd) + "."
        }
    }
    function clock(sec) {
        const h = Math.floor((sec || 0) / 3600) % 24, m = Math.floor(((sec || 0) % 3600) / 60);
        return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m;
    }

    FormCard.FormHeader { title: "Import settings"; visible: root.importSwitches.length > 0 }
    FormCard.FormCard {
        visible: root.importSwitches.length > 0
        FormCard.FormSectionText { text: "Settings relating to how your music files are imported into Roon." }
        Repeater {
            model: root.importSwitches
            delegate: FormCard.FormSwitchDelegate {
                required property string modelData
                text: root.nice(modelData)
                checked: !!root.imp[modelData]
                onToggled: { const c = {}; c[modelData] = checked; Roon.muse("importSettingsSet", { changes: c }); }
            }
        }
    }

    Kirigami.PromptDialog {
        id: cleanConfirm
        title: "Clean up library"
        subtitle: "Remove " + root.junk + " stale files from your library database? This can't be undone."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: cleanConfirm.close() },
            Kirigami.Action { text: "Clean up library"; icon.name: "edit-clear-all"; onTriggered: { Roon.muse("libraryCleanUp", {}); cleanConfirm.close(); } }
        ]
    }
    Kirigami.Dialog {
        id: skippedDialog
        title: "Skipped files"
        preferredWidth: Kirigami.Units.gridUnit * 34
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { visible: root.skipped.length === 0; text: "Roon didn't skip any files."; color: Kirigami.Theme.disabledTextColor }
            Repeater {
                model: root.skipped
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: modelData.path || ""; elide: Text.ElideMiddle }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [modelData.storage, modelData.reason].filter(x => !!x).join(" · ")
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
