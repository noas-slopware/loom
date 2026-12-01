import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Background audio analysis" mode dialog (dialog_audio_analysis_mode), for a Core that schedules background
// work: two boxes, "Scheduled" (follows the background work schedule, the link opens the schedule dialog) and "Unscheduled"
// (any time, with the speed dropdown). Save sends analysisSet {speed}: "Scheduled", or Off / Normal / Fast (+ parallel).
// The Off and Fast answers go through the confirmation the page owns (speedConfirm).
SheetDialog {
    id: root
    readonly property var an: Roon.libraryMaintenance.analysis || ({})
    // The page's speed list ([{text, speed, parallel}]) and its confirmation, and the schedule dialog.
    property var choices: []
    property var scheduleText: ""
    signal scheduleRequested
    signal confirmRequested(var choice)
    property bool scheduled: true
    property int speedIndex: 1

    function openNow() {
        scheduled = an.speed === "Scheduled";
        const i = choices.findIndex(c => c.speed === an.speed && (c.speed !== "Fast" || c.parallel === an.parallel));
        speedIndex = i >= 0 ? i : 1;
        open();
    }
    function save() {
        if (scheduled) {
            Roon.muse("analysisSet", { speed: "Scheduled" });
            close();
        } else {
            const c = choices[speedIndex];
            if (c.speed === "Off" || c.speed === "Fast")
                root.confirmRequested(c);
            else
                Roon.muse("analysisSet", { speed: c.speed });
            close();
        }
    }

    title: "Background audio analysis"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; onTriggered: root.save() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 26
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays."
        }
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormRadioDelegate {
                id: scheduledRadio
                text: "Scheduled"
                description: "Recommended - Audio files will be analyzed according to your background work schedule."
                onToggled: root.scheduled = true
                Binding { target: scheduledRadio; property: "checked"; value: root.scheduled }
            }
            FormCard.FormButtonDelegate {
                text: root.scheduleText
                icon.name: "chronometer"
                onClicked: root.scheduleRequested()
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormRadioDelegate {
                id: unscheduledRadio
                text: "Unscheduled"
                description: "Analysis can happen at any time, including during playback."
                onToggled: root.scheduled = false
                Binding { target: unscheduledRadio; property: "checked"; value: !root.scheduled }
            }
            FormCard.FormComboBoxDelegate {
                enabled: !root.scheduled
                text: "Background audio analysis speed"
                model: root.choices
                textRole: "text"
                currentIndex: root.speedIndex
                onActivated: index => root.speedIndex = index
            }
        }
    }
}
