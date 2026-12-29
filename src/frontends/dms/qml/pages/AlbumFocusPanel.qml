import QtQuick
import QtCore
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Focus panel on My Albums ([N4]): a rounded card of category columns in a horizontal
// scroller with ‹ › at its sides. Each column has an uppercase header (its menu: Pin, and Match
// all / Match any where Roon has it), up to six "Name (count)" rows and View more. Counts come
// from Library::GetAlbumQueryInfo for the current view, so they follow every applied value.
Rectangle {
    id: root
    property var columns: []
    property var applied: []          // albumsView.focus
    property var modes: ({})        // albumsView.modes
    signal valueClicked(var column, var value)
    signal moreClicked(var column)
    signal modeChosen(string column, string mode)

    implicitHeight: 296
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface

    // Pinned columns stay at the left, in the order they were pinned (remembered).
    Settings { id: pins; category: "focus"; property string pinned: "[]" }
    readonly property var pinned: { try { return JSON.parse(pins.pinned); } catch (e) { return []; } }
    readonly property var ordered: {
        const p = root.pinned.map(id => root.columns.find(c => c.id === id)).filter(c => !!c);
        return p.concat(root.columns.filter(c => root.pinned.indexOf(c.id) < 0));
    }
    function togglePin(id) {
        const p = root.pinned.slice();
        const i = p.indexOf(id);
        if (i >= 0) p.splice(i, 1); else p.push(id);
        pins.pinned = JSON.stringify(p);
    }
    function isApplied(col, v) { return root.applied.some(f => f.column === col && f.id === v.id); }
    function modeOf(col) { return root.modes[col] || (col === "labels" ? "any" : "all"); }


    ListView {
        id: strip
        anchors.fill: parent
        anchors.leftMargin: (Style.spacingXL + Style.spacingS) + Style.spacingS
        anchors.rightMargin: (Style.spacingXL + Style.spacingS) + Style.spacingS
        anchors.topMargin: Style.spacingL
        anchors.bottomMargin: Style.spacingM
        orientation: ListView.Horizontal
        spacing: Style.spacingL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: root.ordered
        Behavior on contentX { NumberAnimation { duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        function page(dir) {
            const target = Math.max(0, Math.min(contentWidth - width, contentX + dir * (width - 100)));
            contentX = target;
        }
        delegate: Column {
            id: col
            required property var modelData
            readonly property bool pinnedHere: root.pinned.indexOf(modelData.id) >= 0
            property Item headItem: head
            width: 196
            spacing: 0
            // Header: uppercase title; the column's menu opens from it.
            Item {
                width: parent.width
                height: 32
                Row {
                    id: head
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    DIcon {
                        visible: col.pinnedHere
                        name: "push_pin"
                        size: Style.iconSizeSmall
                        filled: true
                        color: Style.primary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    LineText {
                        text: col.modelData.title.toUpperCase()
                        font.pixelSize: Style.fontSizeSmall
                        font.weight: Style.fontWeightBold
                        font.letterSpacing: 0.8
                        color: Style.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    // Match all / Match any, as Roon's overlap icon.
                    DIcon {
                        visible: !!col.modelData.multi
                        name: root.modeOf(col.modelData.id) === "any" ? "join_full" : "join_inner"
                        size: Style.iconSizeSmall
                        color: Style.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    DIcon {
                        name: "arrow_drop_down"
                        size: Style.iconSizeMedium
                        color: Style.onSurfaceVariant
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea {
                    id: headMouse
                    anchors.fill: head
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openHeader(col.modelData, head)
                }
            }
            Repeater {
                model: col.modelData.values
                delegate: Rectangle {
                    id: valueRow
                    required property var modelData
                    readonly property bool applied: root.isApplied(col.modelData.id, modelData)
                    width: col.width
                    height: 30
                    radius: Style.cornerRadiusS
                    color: valueMouse.pressed ? Style.withAlpha(Style.onSurface, Style.stateLayerPressed)
                         : valueMouse.containsMouse ? Style.withAlpha(Style.onSurface, Style.stateLayerHover) : "transparent"
                    LineText {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: Style.spacingXS
                        anchors.rightMargin: Style.spacingXS
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: valueRow.modelData.text + (valueRow.modelData.count >= 0 ? "  (" + valueRow.modelData.count + ")" : "")
                        color: valueRow.applied ? Style.primary : valueRow.modelData.disabled ? Style.onSurfaceVariant : Style.onSurface
                        font.weight: valueRow.applied ? Style.fontWeightBold : Style.fontWeight
                    }
                    MouseArea {
                        id: valueMouse
                        anchors.fill: parent
                        enabled: !valueRow.modelData.disabled
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.valueClicked(col.modelData, valueRow.modelData)
                    }
                }
            }
            // Roon's line for a column with nothing in it ("No Countries", "Nothing to show", "None available").
            LineText {
                visible: (col.modelData.values || []).length === 0 && !!col.modelData.empty
                x: Style.spacingXS
                height: 30
                verticalAlignment: Text.AlignVCenter
                text: col.modelData.empty || ""
                color: Style.onSurfaceVariant
            }
            Item {
                // Roon's View more: a list, the year histogram on Release date, the bitrate limits on Sample rate.
                visible: col.modelData.more !== "" || (col.modelData.id === "decade" && (col.modelData.years || []).length > 1)
                         || (col.modelData.id === "samplerate" && !!col.modelData.bitrate && col.modelData.bitrate.max > 0)
                width: col.width
                height: 30
                LineText {
                    id: moreText
                    x: Style.spacingXS
                    anchors.verticalCenter: parent.verticalCenter
                    text: "View more"
                    color: Style.primary
                    font.weight: Style.fontWeightMedium
                }
                MouseArea {
                    anchors.fill: moreText
                    anchors.margins: -4
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.moreClicked(col.modelData)
                }
            }
        }
    }
    // ‹ › at the card's sides (Roon: ‹ disabled at the start).
    LoomIconButton {
        anchors.left: parent.left
        anchors.leftMargin: Style.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        buttonSize: Style.buttonHeightXS
        iconSize: Style.iconSizeMedium
        variant: "tonal"
        iconName: "chevron_left"
        tooltipText: "Scroll left"
        enabled: !strip.atXBeginning
        onClicked: strip.page(-1)
    }
    LoomIconButton {
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        buttonSize: Style.buttonHeightXS
        iconSize: Style.iconSizeMedium
        variant: "tonal"
        iconName: "chevron_right"
        tooltipText: "Scroll right"
        enabled: !strip.atXEnd
        onClicked: strip.page(1)
    }
    ActionMenu {
        id: headerMenu
        property string column
        onTriggered: action => {
            if (action === "pin")
                root.togglePin(headerMenu.column);
            else if (action === "all" || action === "any")
                root.modeChosen(headerMenu.column, action);
        }
    }
    function openHeader(column, head) {
        const pinnedHere = root.pinned.indexOf(column.id) >= 0;
        const mode = root.modeOf(column.id);
        const items = [{ text: pinnedHere ? "Unpin" : "Pin", icon: "push_pin", action: "pin" }];
        if (column.multi)
            items.push({ separator: true },
                       { text: "Match all", icon: mode === "all" ? "check" : "", action: "all" },
                       { text: "Match any", icon: mode === "any" ? "check" : "", action: "any" });
        headerMenu.column = column.id;
        headerMenu.items = items;
        const p = head.mapToItem(root, 0, head.height + Style.spacingXS);
        headerMenu.x = Math.min(p.x, root.width - headerMenu.width - Style.spacingS);
        headerMenu.y = p.y;
        headerMenu.open();
    }
    // Screenshot hooks.
    function openHeaderMenu(id) {
        const i = root.ordered.findIndex(c => c.id === id);
        if (i < 0) return;
        strip.positionViewAtIndex(i, ListView.Beginning);
        const item = strip.itemAtIndex(i);
        if (item) root.openHeader(root.ordered[i], item.headItem);
    }
    function scrollTo(id) {
        const i = root.ordered.findIndex(c => c.id === id);
        if (i >= 0) strip.positionViewAtIndex(i, ListView.Beginning);
    }
}
