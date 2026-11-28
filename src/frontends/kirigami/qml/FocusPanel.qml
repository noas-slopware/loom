import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Focus panel on My Albums (survey N4): a rounded card of category columns in a horizontal
// scroller with ‹ › at its sides. Each column has an uppercase header (its menu: Pin, and Match all
// / Match any where Roon has it), up to six "Name (count)" rows and View more. The counts come from
// Library::GetAlbumQueryInfo for the current view, so they follow every applied value.
Rectangle {
    id: root
    property var columns: []          // Roon.focusColumns
    property var applied: []          // albumsView.focus
    property var modes: ({})          // albumsView.modes
    signal valueClicked(var column, var value)
    signal moreClicked(var column)
    signal modeChosen(string column, string mode)

    implicitHeight: Kirigami.Units.gridUnit * 16
    radius: Kirigami.Units.cornerRadius * 2
    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
    border.width: 1
    border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.12)

    // Pinned columns stay at the left, in the order they were pinned (remembered).
    Settings {
        id: pins
        category: "focus"
        property string pinned: "[]"
    }
    readonly property var pinned: { try { return JSON.parse(pins.pinned || "[]"); } catch (e) { return []; } }
    readonly property var ordered: {
        const head = root.pinned.map(id => root.columns.find(c => c.id === id)).filter(c => !!c);
        return head.concat(root.columns.filter(c => root.pinned.indexOf(c.id) < 0));
    }
    function togglePin(id) {
        const p = root.pinned.slice();
        const i = p.indexOf(id);
        if (i >= 0)
            p.splice(i, 1);
        else
            p.push(id);
        pins.pinned = JSON.stringify(p);
    }
    function isApplied(col, v) { return root.applied.some(f => f.column === col && f.id === v.id); }
    function modeOf(col) { return root.modes[col] || (col === "labels" ? "any" : "all"); }
    // Screenshot hook.
    function scrollTo(id) {
        const i = root.ordered.findIndex(c => c.id === id);
        if (i >= 0)
            strip.positionViewAtIndex(i, ListView.Beginning);
    }

    Controls.Label {
        visible: root.columns.length === 0
        anchors.centerIn: parent
        text: "Loading Focus…"
        color: Kirigami.Theme.disabledTextColor
    }

    ListView {
        id: strip
        anchors.fill: parent
        anchors.leftMargin: Kirigami.Units.gridUnit * 2.2
        anchors.rightMargin: Kirigami.Units.gridUnit * 2.2
        anchors.topMargin: Kirigami.Units.smallSpacing
        anchors.bottomMargin: Kirigami.Units.smallSpacing
        orientation: ListView.Horizontal
        spacing: Kirigami.Units.largeSpacing
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.ordered
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * (width - Kirigami.Units.gridUnit * 6)));
            anim.start();
        }
        NumberAnimation { id: anim; target: strip; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }

        delegate: ColumnLayout {
            id: col
            required property var modelData
            readonly property bool pinnedHere: root.pinned.indexOf(modelData.id) >= 0
            width: Kirigami.Units.gridUnit * 12
            height: strip.height
            spacing: 0

            Controls.ToolButton {
                id: head
                Layout.fillWidth: true
                leftPadding: Kirigami.Units.smallSpacing
                down: colMenu.visible
                Accessible.role: Accessible.ButtonMenu
                onClicked: colMenu.popup(head, 0, head.height)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        visible: col.pinnedHere
                        source: "pin"
                        color: Kirigami.Theme.highlightColor
                        isMask: true
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (col.modelData.title || "").toUpperCase()
                        elide: Text.ElideRight
                        font.pointSize: Ui.smallFont.pointSize
                        font.weight: Font.Bold
                        font.letterSpacing: 0.8
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Kirigami.Icon {
                        visible: !!col.modelData.multi
                        source: root.modeOf(col.modelData.id) === "any" ? "merge" : "view-list-details"
                        color: Kirigami.Theme.disabledTextColor
                        isMask: true
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Kirigami.Icon {
                        source: "arrow-down"
                        color: Kirigami.Theme.disabledTextColor
                        isMask: true
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                }
                Controls.Menu {
                    id: colMenu
                    Controls.MenuItem {
                        text: col.pinnedHere ? "Unpin" : "Pin"
                        icon.name: "pin"
                        onTriggered: root.togglePin(col.modelData.id)
                    }
                    Controls.MenuSeparator { visible: !!col.modelData.multi }
                    Controls.MenuItem {
                        visible: !!col.modelData.multi
                        height: visible ? implicitHeight : 0
                        text: "Match all"
                        checkable: true
                        checked: root.modeOf(col.modelData.id) === "all"
                        onTriggered: root.modeChosen(col.modelData.id, "all")
                    }
                    Controls.MenuItem {
                        visible: !!col.modelData.multi
                        height: visible ? implicitHeight : 0
                        text: "Match any"
                        checkable: true
                        checked: root.modeOf(col.modelData.id) === "any"
                        onTriggered: root.modeChosen(col.modelData.id, "any")
                    }
                }
            }

            Repeater {
                model: col.modelData.values || []
                delegate: Controls.ItemDelegate {
                    id: valueRow
                    required property var modelData
                    readonly property bool on: root.isApplied(col.modelData.id, modelData)
                    Layout.fillWidth: true
                    topPadding: Kirigami.Units.smallSpacing
                    bottomPadding: Kirigami.Units.smallSpacing
                    enabled: !modelData.disabled
                    highlighted: on
                    onClicked: root.valueClicked(col.modelData, modelData)
                    contentItem: Controls.Label {
                        text: (valueRow.modelData.text || "") + (valueRow.modelData.count !== undefined && valueRow.modelData.count >= 0 ? "  (" + valueRow.modelData.count + ")" : "")
                        elide: Text.ElideRight
                        font.weight: valueRow.on ? Font.Bold : Font.Normal
                        color: valueRow.on ? Kirigami.Theme.highlightedTextColor : (valueRow.enabled ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor)
                    }
                }
            }
            Controls.ToolButton {
                visible: !!col.modelData.more
                text: "View more"
                flat: true
                font.weight: Font.DemiBold
                Layout.alignment: Qt.AlignLeft
                onClicked: root.moreClicked(col.modelData)
            }
            Item { Layout.fillHeight: true }
        }
    }

    // ‹ › at the card's sides (‹ is disabled at the start).
    Controls.ToolButton {
        anchors.left: parent.left
        anchors.leftMargin: Kirigami.Units.smallSpacing / 2
        anchors.verticalCenter: parent.verticalCenter
        icon.name: "go-previous"
        text: "Scroll left"
        display: Controls.AbstractButton.IconOnly
        enabled: !strip.atXBeginning
        onClicked: strip.page(-1)
    }
    Controls.ToolButton {
        anchors.right: parent.right
        anchors.rightMargin: Kirigami.Units.smallSpacing / 2
        anchors.verticalCenter: parent.verticalCenter
        icon.name: "go-next"
        text: "Scroll right"
        display: Controls.AbstractButton.IconOnly
        enabled: !strip.atXEnd
        onClicked: strip.page(1)
    }
}
