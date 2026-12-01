import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Edit discs", the left pane of Roon's track grouping editor: the discs in their order (drag handle to reorder), a tick to
// select, the number to change, the markers Roon draws ("Currently editing", "Has duplicates", "Multiple album values",
// "Multiple artist values", "Multiple subdirectory values") and the toolbar "Re-number discs", "Sort discs", "Merge", "Delete",
// "Find missing tracks". The confirms and dialogs are the window's: this pane only asks (signals).
ColumnLayout {
    id: root
    property var info: ({})
    property int curDisc: 0
    property var checked: ({})
    readonly property var discs: info.discs && info.discs.length !== undefined ? Array.from(info.discs) : []
    readonly property var checkedNumbers: discs.map(d => d.mediaNumber).filter(n => checked[n] === true)
    signal renumberRequested()
    signal mergeRequested()
    signal removeRequested()
    signal findRequested()
    signal pickDisc(int mediaNumber)

    spacing: Kirigami.Units.smallSpacing

    // Local copy of the discs so a drag moves rows at once; the prop's echo overwrites it when the drag is over.
    property bool stale: false
    property int dragFrom: -1
    property int dragTo: -1
    function sync() {
        if (dragFrom >= 0) {
            stale = true;
            return;
        }
        stale = false;
        const d = discs;
        for (let i = 0; i < d.length; ++i) {
            const o = { mediaNumber: d[i].mediaNumber, title: d[i].title || ("Disc " + d[i].mediaNumber), trackCount: d[i].trackCount || 0,
                        lengthSeconds: d[i].lengthSeconds || 0,
                        markers: (d[i].markers || []).filter(m => m !== "Currently editing").join("|") };
            if (i < discModel.count) discModel.set(i, o); else discModel.append(o);
        }
        while (discModel.count > d.length)
            discModel.remove(discModel.count - 1);
        // Ticks of discs that are gone (renumbered, merged, removed) go too.
        const keep = {};
        for (const d1 of d) if (checked[d1.mediaNumber] === true) keep[d1.mediaNumber] = true;
        if (JSON.stringify(keep) !== JSON.stringify(checked)) checked = keep;
    }
    onDiscsChanged: sync()
    Component.onCompleted: sync()
    ListModel { id: discModel }

    function setAll(on) {
        const c = {};
        if (on) for (const d of discs) c[d.mediaNumber] = true;
        checked = c;
    }

    Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Edit discs" }
    Kirigami.ActionToolBar {
        Layout.fillWidth: true
        alignment: Qt.AlignLeft
        actions: [
            Kirigami.Action { text: "Re-number discs"; icon.name: "format-list-ordered"; enabled: !!root.info.canRenumberDiscs; onTriggered: root.renumberRequested() },
            Kirigami.Action { text: "Sort discs"; icon.name: "view-sort-ascending"; enabled: !!root.info.canSortDiscs; onTriggered: Roon.muse("albumizerSortDiscs") },
            Kirigami.Action { text: "Merge"; icon.name: "merge"; enabled: root.checkedNumbers.length > 0 && root.discs.length > 1; onTriggered: root.mergeRequested() },
            Kirigami.Action { text: "Delete"; icon.name: "edit-delete"; enabled: root.checkedNumbers.length > 0; onTriggered: root.removeRequested() },
            Kirigami.Action { text: "Find missing tracks"; icon.name: "edit-find"; visible: !!root.info.supportsFileSearch; onTriggered: root.findRequested() }
        ]
    }
    Kirigami.Separator { Layout.fillWidth: true }

    ListView {
        id: lv
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: discModel
        boundsBehavior: Flickable.StopAtBounds
        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        moveDisplaced: Transition { YAnimator { duration: Kirigami.Units.shortDuration; easing.type: Easing.InOutQuad } }
        delegate: Item {
            id: slot
            required property int index
            required property var model
            width: ListView.view.width
            height: card.implicitHeight
            readonly property bool current: model.mediaNumber === root.curDisc

            Controls.ItemDelegate {
                id: card
                width: slot.width
                highlighted: slot.current
                onClicked: root.pickDisc(slot.model.mediaNumber)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.CheckBox {
                        checked: root.checked[slot.model.mediaNumber] === true
                        onToggled: { const c = Object.assign({}, root.checked); if (checked) c[slot.model.mediaNumber] = true; else delete c[slot.model.mediaNumber]; root.checked = c; }
                    }
                    Kirigami.ListItemDragHandle {
                        listItem: card
                        listView: lv
                        onMoveRequested: (o, n) => {
                            if (root.dragFrom < 0) root.dragFrom = o;
                            root.dragTo = n;
                            discModel.move(o, n, 1);
                        }
                        onDropped: {
                            const f = root.dragFrom, t = root.dragTo;
                            root.dragFrom = -1;
                            root.dragTo = -1;
                            if (f >= 0 && t >= 0 && f !== t)
                                Roon.muse("albumizerMoveDisc", { from: f, to: t });
                            if (root.stale) root.sync();
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Label { text: "Disc"; font.weight: Font.DemiBold }
                            Controls.TextField {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 3.2
                                horizontalAlignment: TextInput.AlignHCenter
                                inputMethodHints: Qt.ImhDigitsOnly
                                validator: IntValidator { bottom: 1; top: 999 }
                                text: String(slot.model.mediaNumber)
                                onEditingFinished: {
                                    const n = Number(text);
                                    if (n > 0 && n !== slot.model.mediaNumber)
                                        Roon.muse("albumizerSetDisc", { disc: slot.model.mediaNumber, mediaNumber: n });
                                    else
                                        text = String(slot.model.mediaNumber);
                                }
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: Ui.plural(slot.model.trackCount, "track") + "  ·  " + Ui.formatTime(slot.model.lengthSeconds)
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            elide: Text.ElideRight
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.largeSpacing
                            Repeater {
                                model: (slot.current ? ["Currently editing"] : []).concat(slot.model.markers !== "" ? String(slot.model.markers).split("|") : [])
                                delegate: Controls.Label {
                                    required property string modelData
                                    text: modelData
                                    font: modelData === "Currently editing" ? Qt.font({ family: Ui.smallFont.family, pointSize: Ui.smallFont.pointSize, weight: Font.DemiBold }) : Ui.smallFont
                                    color: modelData === "Currently editing" ? Kirigami.Theme.textColor
                                         : modelData === "Has duplicates" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.neutralTextColor
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
