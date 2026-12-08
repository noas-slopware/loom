import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// The big editor window of the metadata wizard and the track grouping editor: a Kirigami.Dialog with its own header
// (title and close button) and footer actions. On a wide window it is a large centred dialog (92 % of the window high,
// at most `maxUnits` grid units wide); under 600 px (a phone) it is a sheet that fills the window, docked to the
// bottom. Children go into the body, `bodyHeight` high: give a pane (ListView) that height, it does not scroll the dialog.
Kirigami.Dialog {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool phone: overlay !== null && overlay.width < 600
    property real maxUnits: 56
    readonly property real wantedHeight: overlay ? (phone ? overlay.height - Kirigami.Units.largeSpacing * 2 : Math.min(overlay.height * 0.92, Kirigami.Units.gridUnit * 58)) : 600
    // What is left for the body between the header and the footer.
    readonly property real bodyHeight: Math.max(Kirigami.Units.gridUnit * 12, wantedHeight - (header ? header.height : Kirigami.Units.gridUnit * 3)
                                                 - (footer ? footer.height : Kirigami.Units.gridUnit * 3) - topPadding - bottomPadding)
    // Compact layouts (one pane at a time, stacked rows) under this width.
    readonly property bool narrow: (overlay ? Math.min(overlay.width, Kirigami.Units.gridUnit * maxUnits) : 600) < Kirigami.Units.gridUnit * 36

    padding: 0
    preferredWidth: overlay ? (phone ? overlay.width : Math.min(overlay.width * 0.94, Kirigami.Units.gridUnit * maxUnits)) : Kirigami.Units.gridUnit * maxUnits
    preferredHeight: wantedHeight
    maximumHeight: wantedHeight
    standardButtons: Kirigami.Dialog.NoButton

    // The footer buttons: unlike customFooterActions this honours each action's `visible`. `primary` is drawn highlighted.
    property list<Kirigami.Action> actions
    property Kirigami.Action primary: null
    // A line to the left of the buttons (a summary, a busy note).
    property string footerNote: ""
    footer: Controls.Control {
        padding: Kirigami.Units.largeSpacing
        topPadding: Kirigami.Units.largeSpacing + 1
        contentItem: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                visible: root.footerNote !== ""
                text: root.footerNote
                elide: Text.ElideRight
                color: Kirigami.Theme.disabledTextColor
            }
            // Right aligned; a long row (a phone) wraps to the next line. Right to left, so the actions go in reverse.
            Flow {
                Layout.fillWidth: true
                layoutDirection: Qt.RightToLeft
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.actions.length
                    delegate: Controls.Button {
                        required property int index
                        readonly property Kirigami.Action act: root.actions[root.actions.length - 1 - index]
                        visible: act.visible
                        action: act
                        highlighted: act === root.primary
                    }
                }
            }
        }
        Kirigami.Separator { anchors { left: parent.left; right: parent.right; top: parent.top } }
    }

    // Explicit geometry: the Dialog's own centring left the footer under the window's bottom edge.
    width: phone && overlay ? overlay.width : implicitWidth
    height: wantedHeight
    x: overlay && parent ? parent.mapFromItem(overlay, phone ? 0 : Math.round((overlay.width - width) / 2), 0).x : 0
    y: overlay && parent ? parent.mapFromItem(overlay, 0, phone ? overlay.height - height : Math.round((overlay.height - height) / 2)).y : 0
}
