import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ZoneIcons.js" as ZoneIcons

// Roon's Zone settings (dialog_zone_settings) and Sleep timer (dialog_zone_timer): mode "settings" | "sleep".
// Settings: the zone name (committed however the dialog closes, only when edited), the zone icon with "Edit zone icon",
// "Zone options" (Crossfade time, Volume leveling, Target volume level, Volume adjustment when loudness is unknown) and
// the zone's audio devices (ZoneSetupSection). Sleep: Roon's five stops (15, 30, 45 min, 1 hr, 2 hrs) on a slider with
// tappable labels, "Set sleep timer" / "Cancel sleep timer" and the status line.
SheetDialog {
    id: root
    property string mode: "settings"
    property var dialogs: null
    property bool limitsTip: false
    readonly property var zs: Roon.zoneSettings
    readonly property var zone: Roon.currentZone || ({})
    readonly property var zoneOutputs: zone.outputs || []
    property bool nameEdited: false
    // Sleep timer: the picked stop (index into stops) until "Set sleep timer".
    readonly property var stops: [15, 30, 45, 60, 120]
    property int stop: 1
    readonly property bool sleepRunning: !!zs.sleepOn || !!zs.sleepPendingAtTrackEnd || !!zone.sleepPendingAtTrackEnd

    title: mode === "sleep" ? "Sleep timer" : "Zone settings"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: root.mode === "sleep" && root.sleepRunning
            text: "Cancel sleep timer"
            icon.name: "chronometer-reset"
            onTriggered: Roon.zoneSetting("sleep", 0)
        },
        Kirigami.Action {
            visible: root.mode === "sleep" && !root.sleepRunning
            text: "Set sleep timer"
            icon.name: "chronometer"
            onTriggered: { Roon.zoneSetting("sleep", root.stops[root.stop]); root.close(); }
        },
        Kirigami.Action {
            visible: root.mode === "settings"
            text: "Done"
            icon.name: "dialog-ok"
            onTriggered: root.close()
        }
    ]
    onAboutToShow: {
        nameField.text = zs.name || zone.name || "";
        nameEdited = false;
        const i = stops.indexOf(Number(zs.sleepMinutes));
        stop = i >= 0 ? i : 1;
    }
    onOpened: if (mode === "settings" && !Kirigami.Settings.isMobile) nameField.forceActiveFocus()
    onClosed: limitsTip = false
    function commitName() {
        const t = nameField.text.trim();
        if (mode === "settings" && nameEdited && t !== (zs.name || ""))
            Roon.zoneSetting("name", t);
        nameEdited = false;
    }
    onAboutToHide: commitName()
    function minutesLeft() {
        if (!zs.sleepUntil) return Number(zs.sleepMinutes) || 0;
        return Math.max(1, Math.round((new Date(zs.sleepUntil).getTime() - Date.now()) / 60000));
    }
    // A running timer's line refreshes once a minute while the dialog shows.
    Timer { id: tick; property int n: 0; interval: 60000; repeat: true; running: root.opened && root.mode === "sleep" && !!root.zs.sleepOn; onTriggered: n++ }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // ---------------------------------------------------------------- Zone settings
        Kirigami.FormLayout {
            visible: root.mode === "settings"
            Layout.fillWidth: true
            Controls.TextField {
                id: nameField
                Kirigami.FormData.label: root.zoneOutputs.length > 1 ? "Grouped zone name:" : "Zone name:"
                Layout.fillWidth: true
                placeholderText: root.zoneOutputs.map(o => o.name || "Unnamed").join(" + ")
                onTextEdited: root.nameEdited = true
                onAccepted: root.commitName()
            }
            RowLayout {
                Kirigami.FormData.label: "Zone icon:"
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    source: ZoneIcons.iconFor(Roon.zoneSetup && Roon.zoneSetup.zone ? Roon.zoneSetup.zone.iconKey : "")
                }
                Controls.Button {
                    text: "Edit zone icon"
                    icon.name: "document-edit"
                    onClicked: iconPicker.open()
                }
            }
        }
        Kirigami.Heading { visible: root.mode === "settings"; level: 4; text: "Zone options" }
        Kirigami.FormLayout {
            visible: root.mode === "settings"
            Layout.fillWidth: true
            Controls.ComboBox {
                visible: root.zs.analysisSupported !== false
                Kirigami.FormData.label: "Crossfade time:"
                implicitWidth: Kirigami.Units.gridUnit * 10   // a fixed width: Breeze's ComboBox width loops with the FormLayout otherwise
                readonly property var values: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
                model: values.map(s => s === 1 ? "1 second" : s + " seconds")
                currentIndex: Math.max(0, values.indexOf(Number(root.zs.crossfade || 0)))
                onActivated: index => Roon.zoneSetting("crossfade", values[index])
            }
            Controls.ComboBox {
                visible: root.zs.analysisSupported !== false
                Kirigami.FormData.label: "Volume leveling:"
                implicitWidth: Kirigami.Units.gridUnit * 10
                model: ["Off", "Track", "Album", "Auto"]
                currentIndex: Math.max(0, Math.min(3, Number(root.zs.leveling || 0)))
                onActivated: index => Roon.zoneSetting("leveling", index)
            }
            Controls.ComboBox {
                visible: !!root.zs.supportsLevelingTarget || !!root.zone.supportsLevelingTarget
                Kirigami.FormData.label: "Target volume level:"
                implicitWidth: Kirigami.Units.gridUnit * 10
                readonly property var values: [-14, -15, -16, -17, -18, -19, -20, -21, -22, -23, -24, -25]
                model: values.map(v => v === -14 ? "-14LUFS (Default)" : v + "LUFS")
                currentIndex: Math.max(0, values.indexOf(Number(root.zs.levelingTarget !== undefined ? root.zs.levelingTarget : -14)))
                onActivated: index => Roon.zoneSetting("levelingTarget", values[index])
            }
            Controls.ComboBox {
                visible: !!root.zs.supportsLevelingDefault || !!root.zone.supportsLevelingDefault
                Kirigami.FormData.label: "Volume adjustment when loudness is unknown:"
                implicitWidth: Kirigami.Units.gridUnit * 10
                readonly property var values: Array.from({ length: 25 }, (_, i) => -i)
                model: values.map(v => v === 0 ? "No Adjustment" : v + "dB")
                currentIndex: Math.max(0, values.indexOf(Number(root.zs.levelingDefault || 0)))
                onActivated: index => Roon.zoneSetting("levelingDefault", values[index])
            }
        }
        ZoneSetupSection {
            visible: root.mode === "settings"
            Layout.fillWidth: true
            dialogs: root.dialogs
            limitsTip: root.limitsTip
        }

        // ---------------------------------------------------------------- Sleep timer
        ColumnLayout {
            visible: root.mode === "sleep"
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                visible: root.zoneOutputs.length <= 1
                text: root.zone.name || ""
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            // A grouped zone: its endpoints with their names, editable (Roon's "Unnamed" placeholder).
            Repeater {
                model: root.mode === "sleep" && root.zoneOutputs.length > 1 ? root.zoneOutputs : []
                delegate: Controls.TextField {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.endpointName !== undefined ? modelData.endpointName : (modelData.name || "")
                    placeholderText: "Unnamed"
                    onEditingFinished: if (text.trim() !== (modelData.endpointName || "")) Roon.muse("outputRename", { output: modelData.id, name: text.trim() })
                }
            }
            Controls.Slider {
                Layout.fillWidth: true
                enabled: !root.sleepRunning
                from: 0
                to: 4
                stepSize: 1
                snapMode: Controls.Slider.SnapAlways
                value: root.stop
                onMoved: root.stop = Math.round(value)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 0
                Repeater {
                    model: ["15 min", "30 min", "45 min", "1 hr", "2 hrs"]
                    delegate: Controls.Button {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        flat: true
                        enabled: !root.sleepRunning
                        checkable: true
                        checked: root.stop === index
                        // 44 px touch targets on a phone.
                        implicitHeight: Kirigami.Settings.isMobile ? Kirigami.Units.gridUnit * 2.5
                                      : Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
                        text: modelData
                        onClicked: root.stop = index
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.sleepRunning
                wrapMode: Text.Wrap
                font.weight: Font.Medium
                text: {
                    tick.n;
                    if (root.zs.sleepPendingAtTrackEnd || root.zone.sleepPendingAtTrackEnd)
                        return "Playback will stop at the end of this track";
                    const m = root.minutesLeft();
                    return m === 1 ? "Playback stops in 1 minute" : "Playback stops in " + m + " minutes";
                }
            }
        }
    }

    ZoneIconPicker { id: iconPicker; parent: root.parent }
    function shotIcons() { iconPicker.open(); }
}
