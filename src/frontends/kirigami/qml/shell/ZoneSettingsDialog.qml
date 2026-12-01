import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Zone settings (zone name, crossfade, volume leveling) and Sleep timer (DMS
// ZoneSettingsDialog): mode "settings" | "sleep". The name is committed however the dialog
// closes (Done, Enter, Escape, a click outside) and only when it was edited; crossfade and
// leveling apply at once. Sleep: 15 min / 30 min / 45 min / 1 hr / 2 hrs, current one checked,
// "Stops at HH:mm." while on, Turn off.
Kirigami.Dialog {
    id: root
    property string mode: "settings"
    readonly property var zs: Roon.zoneSettings
    property bool nameEdited: false

    title: mode === "sleep" ? "Sleep timer" : "Zone settings"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: root.mode === "sleep" && !!root.zs.sleepOn
            text: "Turn off"
            icon.name: "chronometer-reset"
            onTriggered: Roon.zoneSetting("sleep", 0)
        },
        Kirigami.Action {
            text: "Done"
            icon.name: "dialog-ok"
            onTriggered: root.close()
        }
    ]
    onAboutToShow: { nameField.text = zs.name || Roon.currentZone.name || ""; nameEdited = false; }
    onOpened: if (mode === "settings") nameField.forceActiveFocus()
    function commitName() {
        const t = nameField.text.trim();
        if (mode === "settings" && nameEdited && t !== "" && t !== (zs.name || ""))
            Roon.zoneSetting("name", t);
        nameEdited = false;
    }
    onAboutToHide: { commitName(); setupSection.cancel(); }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.FormLayout {
            visible: root.mode === "settings"
            Layout.fillWidth: true
            Controls.TextField {
                id: nameField
                Kirigami.FormData.label: (Roon.currentZone.outputs || []).length > 1 ? "Grouped zone name:" : "Zone name:"
                Layout.fillWidth: true
                onTextEdited: root.nameEdited = true
                onAccepted: root.commitName()
            }
            Controls.ComboBox {
                Kirigami.FormData.label: "Crossfade time:"
                implicitWidth: Kirigami.Units.gridUnit * 10   // a fixed width: Breeze's ComboBox width loops with the FormLayout otherwise
                readonly property var values: [0, 2, 4, 6, 8, 10]
                model: values.map(s => s === 0 ? "Off" : s + " seconds")
                currentIndex: Math.max(0, values.indexOf(Number(root.zs.crossfade || 0)))
                onActivated: index => Roon.zoneSetting("crossfade", values[index])
            }
            Controls.ComboBox {
                Kirigami.FormData.label: "Volume leveling:"
                implicitWidth: Kirigami.Units.gridUnit * 10
                model: ["Off", "Track", "Album", "Auto"]
                currentIndex: Math.max(0, Math.min(3, Number(root.zs.leveling || 0)))
                onActivated: index => Roon.zoneSetting("leveling", index)
            }
        }

        ZoneSetupSection {
            id: setupSection
            visible: root.mode === "settings"
            Layout.fillWidth: true
        }

        ColumnLayout {
            visible: root.mode === "sleep"
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: root.zs.sleepOn && root.zs.sleepUntil ? "Stops at " + Qt.formatTime(new Date(root.zs.sleepUntil), "HH:mm") + "."
                                                            : "Playback stops after:"
                wrapMode: Text.Wrap
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: [15, 30, 45, 60, 120]
                    delegate: Controls.Button {
                        required property int modelData
                        // 44 px touch targets on a phone.
                        implicitHeight: Kirigami.Settings.isMobile ? Kirigami.Units.gridUnit * 2.5
                                      : Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
                        text: modelData < 60 ? modelData + " min" : (modelData / 60) + (modelData === 60 ? " hr" : " hrs")
                        checkable: true
                        checked: !!root.zs.sleepOn && Number(root.zs.sleepMinutes) === modelData
                        onClicked: Roon.zoneSetting("sleep", modelData)
                    }
                }
            }
        }
    }
}
