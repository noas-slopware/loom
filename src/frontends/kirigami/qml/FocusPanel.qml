import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Focus panel on the library browsers (survey N4): a rounded card of category columns in a horizontal
// scroller with ‹ › at its sides (‹ disabled at the start, › at the end). Each column is a FocusColumn: uppercase header
// (its menu: Pin, and Match all / Match any where Roon has it), up to six "Name (count)" rows, Roon's empty line and
// View more. While the info loads the columns are empty: Roon shows no loading text. The counts come from the Core's
// query info for the current view, so they follow every applied value.
Rectangle {
    id: root
    property var columns: []          // Roon.focusColumns
    property var applied: []          // the page's view.focus
    property var modes: ({})          // the page's view.modes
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
    FocusLayout {
        id: lay
        columns: root.columns
        pinned: root.pinned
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
    // Screenshot hook.
    function scrollTo(id) {
        const i = lay.display.findIndex(c => c.id === id);
        if (i >= 0)
            strip.positionViewAtIndex(i, ListView.Beginning);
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
        model: lay.display
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * (width - Kirigami.Units.gridUnit * 6)));
            anim.start();
        }
        NumberAnimation { id: anim; target: strip; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }

        delegate: FocusColumn {
            required property var modelData
            width: Kirigami.Units.gridUnit * 12
            height: strip.height
            disp: modelData
            applied: root.applied
            modes: root.modes
            pinnable: true
            pinned: root.pinned.indexOf(modelData.id) >= 0
            onPinToggled: root.togglePin(modelData.id)
            onValueClicked: (column, value) => root.valueClicked(column, value)
            onMoreClicked: column => root.moreClicked(column)
            onModeChosen: (column, mode) => root.modeChosen(column, mode)
        }
    }

    // ‹ › at the card's sides.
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
