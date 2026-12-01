import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's schedule dialog for background work (dialog_background_work_schedule): the window in which the server may run
// metadata updates and maintenance, as an hour with AM / PM for "Start time" and "End time", the warning "The window must be
// at least 4 hours long", the switch "Disable schedule (run continuously)" and "Reset to defaults" (1 AM to 5 AM, the Core's
// own defaults). Save sends analysisSet {scheduleStart, scheduleEnd, scheduleDisabled} (seconds after midnight).
SheetDialog {
    id: root
    readonly property var an: Roon.libraryMaintenance.analysis || ({})
    property int startHour: 1
    property bool startPm: false
    property int endHour: 5
    property bool endPm: false
    property bool disabledSchedule: false
    readonly property int startSec: ((startHour % 12) + (startPm ? 12 : 0)) * 3600
    readonly property int endSec: ((endHour % 12) + (endPm ? 12 : 0)) * 3600
    readonly property int windowSec: (endSec - startSec + 86400) % 86400
    readonly property bool tooShort: !disabledSchedule && windowSec < 4 * 3600
    readonly property bool isDefault: startSec === 3600 && endSec === 18000

    // "12 AM", "N AM", "12 PM", "N PM" (a time that is not on the hour keeps its minutes).
    function hourText(sec) {
        const h = Math.floor((sec || 0) / 3600) % 24, m = Math.floor(((sec || 0) % 3600) / 60);
        const h12 = h % 12 === 0 ? 12 : h % 12;
        return h12 + (m > 0 ? ":" + (m < 10 ? "0" : "") + m : "") + (h < 12 ? " AM" : " PM");
    }
    function load(sec, which) {
        const h = Math.floor(sec / 3600) % 24;
        if (which === "start") { startHour = h % 12 === 0 ? 12 : h % 12; startPm = h >= 12; }
        else { endHour = h % 12 === 0 ? 12 : h % 12; endPm = h >= 12; }
    }
    function openNow() {
        load(an.scheduleStart !== undefined ? an.scheduleStart : 3600, "start");
        load(an.scheduleEnd !== undefined ? an.scheduleEnd : 18000, "end");
        disabledSchedule = !!an.scheduleDisabled;
        open();
    }
    function resetDefaults() { load(3600, "start"); load(18000, "end"); disabledSchedule = false; }
    function save() {
        Roon.muse("analysisSet", { scheduleStart: startSec, scheduleEnd: endSec, scheduleDisabled: disabledSchedule });
        close();
    }

    title: "Background Work"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: !root.tooShort; onTriggered: root.save() }
    ]

    component HourRow: FormCard.AbstractFormDelegate {
        id: hr
        property string label
        property int hour
        property bool pm
        signal hourPicked(int value)
        signal pmPicked(bool value)
        hoverEnabled: false
        background: null
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; text: hr.label }
            Controls.SpinBox { from: 1; to: 12; value: hr.hour; editable: true; onValueModified: hr.hourPicked(value) }
            Controls.ComboBox { model: ["AM", "PM"]; currentIndex: hr.pm ? 1 : 0; onActivated: index => hr.pmPicked(index === 1) }
        }
    }

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormSectionText { text: "Configure when your server can run background metadata updates and maintenance processes." }
            FormCard.FormLinkDelegate { text: "Learn more"; url: "https://go.roonlabs.com/Roon/Help_BackgroundWork" }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                text: "Disable schedule (run continuously)"
                checked: root.disabledSchedule
                onToggled: root.disabledSchedule = checked
            }
            FormCard.FormDelegateSeparator {}
            HourRow {
                enabled: !root.disabledSchedule
                label: "Start time"
                hour: root.startHour
                pm: root.startPm
                onHourPicked: value => root.startHour = value
                onPmPicked: value => root.startPm = value
            }
            FormCard.FormTextDelegate {
                enabled: !root.disabledSchedule
                text: "To"
                textItem.horizontalAlignment: Text.AlignHCenter
            }
            HourRow {
                enabled: !root.disabledSchedule
                label: "End time"
                hour: root.endHour
                pm: root.endPm
                onHourPicked: value => root.endHour = value
                onPmPicked: value => root.endPm = value
            }
            FormCard.FormTextDelegate {
                visible: root.tooShort
                text: "The window must be at least 4 hours long"
                textItem.color: Kirigami.Theme.negativeTextColor
            }
            FormCard.FormButtonDelegate {
                visible: !root.isDefault || root.disabledSchedule
                text: "Reset to defaults"
                icon.name: "edit-undo"
                onClicked: root.resetDefaults()
            }
        }
    }
}
