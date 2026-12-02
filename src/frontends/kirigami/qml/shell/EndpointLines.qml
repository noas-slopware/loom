import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One line per endpoint of a zone, as Roon's zone rows draw them: the endpoint's name ("Unnamed" when it has none,
// then a text field to name it: outputRename), the device line under it (`device`), the private badge ("Private
// audio output") and the unavailable marker ("Zone is not available").
ColumnLayout {
    id: root
    property var outputs: []
    property bool onHighlight: false
    spacing: 0
    Repeater {
        model: root.outputs
        delegate: ColumnLayout {
            id: ep
            required property var modelData
            readonly property string epName: modelData.endpointName !== undefined ? modelData.endpointName : (modelData.name || "")
            readonly property color fg: root.onHighlight ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            readonly property color dim: root.onHighlight ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
            Layout.fillWidth: true
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    visible: ep.epName !== ""
                    Layout.fillWidth: true
                    text: ep.epName
                    elide: Text.ElideRight
                    font: Ui.smallFont
                    color: ep.fg
                    opacity: ep.modelData.available === false ? 0.6 : 1
                }
                Controls.TextField {
                    visible: ep.epName === ""
                    Layout.fillWidth: true
                    placeholderText: "Unnamed"
                    font: Ui.smallFont
                    onAccepted: if (text.trim() !== "") Roon.muse("outputRename", { output: ep.modelData.id, name: text.trim() })
                }
                Kirigami.Icon {
                    visible: !!ep.modelData.isPrivate
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "object-locked"
                    color: ep.dim
                    HoverHandler { id: privHover }
                    Controls.ToolTip.visible: ClientOptions.tooltips && privHover.hovered
                    Controls.ToolTip.text: "Private audio output"
                }
                Kirigami.Icon {
                    visible: ep.modelData.available === false
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: "data-error"
                    HoverHandler { id: errHover }
                    Controls.ToolTip.visible: ClientOptions.tooltips && errHover.hovered
                    Controls.ToolTip.text: "Zone is not available"
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: ep.modelData.device || ""
                elide: Text.ElideRight
                font: Ui.smallFont
                color: ep.dim
            }
        }
    }
}
