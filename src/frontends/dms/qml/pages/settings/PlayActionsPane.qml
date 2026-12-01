import QtQuick
import Loom

// Roon's Settings > Play actions (settings_play_actions_pane, menu_customize_play_buttons): one row per
// kind with "Customize"; the popup has a switch per action the kind allows, a drag handle to reorder,
// "One click action" under the first row and "Reset to default". Every change is saved at once with
// setSetting {key: "playActions", value: {id, items}} (items: null resets).
Column {
    id: root
    readonly property var pa: Roon.playActions || ({})
    readonly property var cats: pa.categories || []
    readonly property var labels: pa.labels || ({})
    spacing: 2
    function label(how) { return labels[how] || how; }
    function save(id, items) { Roon.muse("setSetting", { key: "playActions", value: { id: id, items: items } }); }
    function open(id) { custom.catId = id; custom.open(); }

    StyledText { width: parent.width; topPadding: Ui.spacingL; bottomPadding: Ui.spacingS; leftPadding: Ui.spacingS; text: "Play actions"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; color: Theme.primary }
    StyledText { width: parent.width; leftPadding: Ui.spacingS; bottomPadding: Ui.spacingS; text: "Customize which options are displayed when playing different kinds of content."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Repeater {
        model: root.cats
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: root.width
            height: Math.max(72, rowText.implicitHeight + Ui.spacingM * 2)
            first: index === 0
            last: index === root.cats.length - 1
            onClicked: root.open(modelData.id)
            Column {
                id: rowText
                anchors.left: parent.left
                anchors.right: custBtn.left
                anchors.rightMargin: Ui.spacingL
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: row.modelData.name; font.pixelSize: Ui.fontSizeLarge }
                StyledText { width: parent.width; text: (row.modelData.items || []).map(h => root.label(h)).join(", "); color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
            DButton { id: custBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: "Customize"; buttonHeight: Ui.buttonHeightXS; onClicked: root.open(row.modelData.id) }
        }
    }

    DDialog {
        id: custom
        property string catId
        readonly property var cat: root.cats.find(c => c.id === catId) || null
        readonly property var on: cat ? cat.items || [] : []
        // The enabled actions in the user's order, then the rest of the kind's valid ones.
        readonly property var rows: cat ? on.concat((cat.valid || []).filter(h => on.indexOf(h) < 0)) : []
        heading: cat ? cat.name : ""
        bodySpacing: 2
        Repeater {
            model: custom.rows
            delegate: ListRow {
                id: ar
                required property string modelData
                required property int index
                readonly property bool enabledAction: custom.on.indexOf(modelData) >= 0
                width: custom.availableWidth
                height: index === 0 && enabledAction ? 72 : 56
                first: index === 0
                last: index === custom.rows.length - 1
                onClicked: toggle(!enabledAction)
                z: grab.drag.active ? 10 : 0
                function toggle(v) {
                    const items = custom.on.slice();
                    if (v) items.push(modelData); else items.splice(items.indexOf(modelData), 1);
                    root.save(custom.catId, items);
                }
                DIcon {
                    id: handle
                    anchors.verticalCenter: parent.verticalCenter
                    name: "drag_indicator"
                    size: Ui.iconSizeMedium
                    color: Theme.onSurfaceVariant
                    opacity: ar.enabledAction ? 1 : 0.38
                    MouseArea {
                        id: grab
                        anchors.fill: parent
                        anchors.margins: -6
                        enabled: ar.enabledAction
                        cursorShape: Qt.SizeVerCursor
                        drag.target: ar
                        drag.axis: Drag.YAxis
                        property real startY: 0
                        onPressed: startY = ar.y
                        onReleased: {
                            const steps = Math.round((ar.y - startY) / 58);
                            ar.y = startY;
                            const items = custom.on.slice();
                            const from = items.indexOf(ar.modelData);
                            const to = Math.max(0, Math.min(items.length - 1, from + steps));
                            if (from < 0 || to === from) return;
                            items.splice(from, 1);
                            items.splice(to, 0, ar.modelData);
                            root.save(custom.catId, items);
                        }
                    }
                }
                Column {
                    anchors.left: handle.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: sw.left
                    anchors.rightMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: root.label(ar.modelData); font.pixelSize: Ui.fontSizeLarge }
                    StyledText { visible: ar.index === 0 && ar.enabledAction; text: "One click action"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall }
                }
                DToggle { id: sw; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: ar.enabledAction; onToggled: v => ar.toggle(v) }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Reset to default"; onClicked: root.save(custom.catId, null) },
            DButton { variant: "filled"; text: "Done"; onClicked: custom.close() }
        ]
    }
}
