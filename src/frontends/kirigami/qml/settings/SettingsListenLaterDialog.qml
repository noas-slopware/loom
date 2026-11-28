import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Listen Later "played" thresholds (Core-side, per profile): move content to the Played
// section after a duration or a percentage played, either one.
Kirigami.Dialog {
    id: root
    readonly property var durationStops: [
        { label: "Never", value: 0 }, { label: "15 min", value: 900 },
        { label: "30 min", value: 1800 }, { label: "1 hr", value: 3600 }, { label: "2 hrs", value: 7200 }
    ]
    readonly property var percentStops: [
        { label: "Never", value: 0.0 }, { label: "25%", value: 0.25 },
        { label: "50%", value: 0.5 }, { label: "75%", value: 0.75 }, { label: "100%", value: 1.0 }
    ]
    readonly property bool ready: !!Roon.listenLaterPrefs.loaded
    readonly property int durIndex: {
        const cur = Roon.listenLaterPrefs.duration !== undefined ? Roon.listenLaterPrefs.duration : 1800;
        const i = durationStops.findIndex(s => s.value === cur);
        return i >= 0 ? i : 2;
    }
    readonly property int pctIndex: {
        const cur = Roon.listenLaterPrefs.percent !== undefined ? Roon.listenLaterPrefs.percent : 0.25;
        const i = percentStops.findIndex(s => Math.abs(s.value - cur) < 0.01);
        return i >= 0 ? i : 1;
    }

    title: "Listen Later"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    component Stops: ColumnLayout {
        id: stops
        property string heading
        property var stopList: []
        property int current: 0
        signal picked(int index)
        Layout.fillWidth: true
        spacing: 0
        enabled: root.ready
        opacity: enabled ? 1 : 0.5
        Controls.Label { text: stops.heading; font.weight: Font.DemiBold }
        Controls.Slider {
            id: slider
            Layout.fillWidth: true
            from: 0; to: 4; stepSize: 1
            snapMode: Controls.Slider.SnapAlways
            onMoved: stops.picked(Math.round(value))
            Binding { target: slider; property: "value"; value: stops.current; when: !slider.pressed }
        }
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                model: stops.stopList
                delegate: Controls.Label {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    horizontalAlignment: index === 0 ? Text.AlignLeft : index === 4 ? Text.AlignRight : Text.AlignHCenter
                    text: modelData.label
                    font.pointSize: Ui.smallFont.pointSize
                    color: index === stops.current ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    font.weight: index === stops.current ? Font.Bold : Font.Normal
                }
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.ready ? "Move content to the Played section after either:"
                             : "Move content to the Played section after either: (connect to your Core to change these)"
        }
        Stops {
            heading: "Duration played"
            stopList: root.durationStops
            current: root.durIndex
            onPicked: i => Roon.setListenLaterThreshold("duration", root.durationStops[i].value)
        }
        Stops {
            heading: "Percentage played (albums and tracks only)"
            stopList: root.percentStops
            current: root.pctIndex
            onPicked: i => Roon.setListenLaterThreshold("percent", root.percentStops[i].value)
        }
    }
}
