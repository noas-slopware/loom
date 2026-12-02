import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Edit tracks - Disc N", the right pane of Roon's track grouping editor: the tracks of the current disc (drag handle to
// reorder, tick to select, Disc and Track numbers to change) with Title, Album, Artist, Duration and the file information
// (its path; the info icon opens the file tags when loomd sends them). Toolbar: "Re-number tracks", "Sort tracks",
// "Move to disc", "Delete". The confirms and dialogs are the window's (signals).
ColumnLayout {
    id: root
    property var info: ({})
    property int curDisc: 0
    property bool narrow: false
    property var checked: ({})
    readonly property var discs: info.discs && info.discs.length !== undefined ? Array.from(info.discs) : []
    readonly property var disc: discs.find(d => d.mediaNumber === curDisc) || null
    readonly property var tracks: disc && disc.tracks && disc.tracks.length !== undefined ? Array.from(disc.tracks) : []
    readonly property var checkedOids: tracks.map(t => String(t.oid)).filter(o => checked[o] === true)
    signal renumberRequested()
    signal moveRequested()
    signal removeRequested()
    signal tagsRequested(var tags, string title)

    spacing: Kirigami.Units.smallSpacing

    readonly property real checkW: Kirigami.Units.gridUnit * 2
    readonly property real handleW: Kirigami.Units.gridUnit * 1.6
    readonly property real numW: Kirigami.Units.gridUnit * 3.4
    readonly property real durW: Kirigami.Units.gridUnit * 3.4

    function tagsOf(oid) {
        const t = tracks.find(x => String(x.oid) === String(oid));
        return t ? (t.fileTags || t.tags || []) : [];
    }
    function pathOf(oid) {
        const t = tracks.find(x => String(x.oid) === String(oid));
        return t ? (t.path || "") : "";
    }

    property bool stale: false
    property int dragFrom: -1
    property int dragTo: -1
    function sync() {
        if (dragFrom >= 0) {
            stale = true;
            return;
        }
        stale = false;
        const d = tracks;
        for (let i = 0; i < d.length; ++i) {
            const o = { oid: String(d[i].oid), mediaNumber: d[i].mediaNumber, trackNumber: d[i].trackNumber, title: d[i].title || "",
                        album: d[i].album || "", artist: d[i].artist || "", path: d[i].path || "", duration: d[i].duration || "",
                        fileMediaNumber: d[i].fileMediaNumber === null || d[i].fileMediaNumber === undefined ? -1 : d[i].fileMediaNumber,
                        fileTrackNumber: d[i].fileTrackNumber === null || d[i].fileTrackNumber === undefined ? -1 : d[i].fileTrackNumber,
                        edited: !!d[i].edited, duplicate: !!d[i].duplicate, hasTags: (d[i].fileTags || d[i].tags || []).length > 0 };
            if (i < trackModel.count) trackModel.set(i, o); else trackModel.append(o);
        }
        while (trackModel.count > d.length)
            trackModel.remove(trackModel.count - 1);
        const keep = {};
        for (const t of d) if (checked[String(t.oid)] === true) keep[String(t.oid)] = true;
        if (JSON.stringify(keep) !== JSON.stringify(checked)) checked = keep;
    }
    onTracksChanged: sync()
    Component.onCompleted: sync()
    ListModel { id: trackModel }

    function setAll(on) {
        const c = {};
        if (on) for (const t of tracks) c[String(t.oid)] = true;
        checked = c;
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.CheckBox {
            tristate: true
            visible: root.tracks.length > 0
            checkState: root.checkedOids.length === 0 ? Qt.Unchecked : (root.checkedOids.length === root.tracks.length ? Qt.Checked : Qt.PartiallyChecked)
            nextCheckState: () => { root.setAll(root.checkedOids.length < root.tracks.length); return root.checkedOids.length < root.tracks.length ? Qt.Unchecked : Qt.Checked; }
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Select all tracks"
        }
        Kirigami.Heading { Layout.fillWidth: true; level: 4; elide: Text.ElideRight; text: "Edit tracks - Disc " + root.curDisc }
    }
    Kirigami.ActionToolBar {
        Layout.fillWidth: true
        alignment: Qt.AlignLeft
        actions: [
            Kirigami.Action { text: "Re-number tracks"; icon.name: "format-list-ordered"; enabled: !!root.disc && !!root.disc.canRenumberTracks; onTriggered: root.renumberRequested() },
            Kirigami.Action { text: "Sort tracks"; icon.name: "view-sort-ascending"; enabled: !!root.disc && !!root.disc.canSortTracks; onTriggered: Roon.muse("albumizerSortTracks", { disc: root.curDisc }) },
            Kirigami.Action { text: "Move to disc"; icon.name: "go-jump"; enabled: root.checkedOids.length > 0; onTriggered: root.moveRequested() },
            Kirigami.Action { text: "Delete"; icon.name: "edit-delete"; enabled: root.checkedOids.length > 0; onTriggered: root.removeRequested() }
        ]
    }
    // Column captions (wide).
    RowLayout {
        Layout.fillWidth: true
        visible: !root.narrow && root.tracks.length > 0
        spacing: Kirigami.Units.smallSpacing
        Item { implicitWidth: root.checkW + root.handleW + Kirigami.Units.smallSpacing * 2 }
        Controls.Label { Layout.preferredWidth: root.numW; text: "Disc"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.preferredWidth: root.numW; text: "Track"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.preferredWidth: root.durW; text: "Duration"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 3; text: "Title"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Album"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 2; text: "Artist"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Item { implicitWidth: Kirigami.Units.gridUnit * 2 }
    }
    Kirigami.Separator { Layout.fillWidth: true }

    ListView {
        id: lv
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: trackModel
        boundsBehavior: Flickable.StopAtBounds
        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        moveDisplaced: Transition { YAnimator { duration: Kirigami.Units.shortDuration; easing.type: Easing.InOutQuad } }
        delegate: Item {
            id: slot
            required property int index
            required property var model
            width: ListView.view.width
            height: card.implicitHeight

            Controls.ItemDelegate {
                id: card
                width: slot.width
                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                highlighted: root.checked[slot.model.oid] === true
                onClicked: { const c = Object.assign({}, root.checked); if (c[slot.model.oid]) delete c[slot.model.oid]; else c[slot.model.oid] = true; root.checked = c; }
                contentItem: ColumnLayout {
                    spacing: 0
                    GridLayout {
                        Layout.fillWidth: true
                        columns: root.narrow ? 4 : 9
                        columnSpacing: Kirigami.Units.smallSpacing
                        rowSpacing: Kirigami.Units.smallSpacing

                        Controls.CheckBox {
                            Layout.preferredWidth: root.checkW
                            checked: root.checked[slot.model.oid] === true
                            onToggled: { const c = Object.assign({}, root.checked); if (checked) c[slot.model.oid] = true; else delete c[slot.model.oid]; root.checked = c; }
                        }
                        Kirigami.ListItemDragHandle {
                            Layout.preferredWidth: root.handleW
                            listItem: card
                            listView: lv
                            onMoveRequested: (o, n) => {
                                if (root.dragFrom < 0) root.dragFrom = o;
                                root.dragTo = n;
                                trackModel.move(o, n, 1);
                            }
                            onDropped: {
                                const f = root.dragFrom, t = root.dragTo;
                                root.dragFrom = -1;
                                root.dragTo = -1;
                                if (f >= 0 && t >= 0 && f !== t)
                                    Roon.muse("albumizerMoveTrack", { disc: root.curDisc, from: f, to: t });
                                if (root.stale) root.sync();
                            }
                        }
                        // Narrow: the title takes the rest of the first line; wide: the numbers come first.
                        Controls.Label {
                            visible: root.narrow
                            Layout.fillWidth: true
                            text: slot.model.title
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Controls.ToolButton {
                            visible: root.narrow && slot.model.hasTags
                            icon.name: "documentinfo"
                            display: Controls.AbstractButton.IconOnly
                            text: "File tags"
                            onClicked: root.tagsRequested(root.tagsOf(slot.model.oid), root.pathOf(slot.model.oid))
                        }
                        Item { visible: root.narrow && !slot.model.hasTags; implicitWidth: 1 }

                        Controls.TextField {
                            id: discField
                            Layout.preferredWidth: root.numW
                            placeholderText: "Disc"
                            horizontalAlignment: TextInput.AlignHCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 999 }
                            text: String(slot.model.mediaNumber)
                            color: slot.model.duplicate ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                            onEditingFinished: {
                                const n = Number(text);
                                if (n > 0 && n !== slot.model.mediaNumber)
                                    Roon.muse("albumizerSetTrack", { track: slot.model.oid, mediaNumber: n });
                                else
                                    text = String(slot.model.mediaNumber);
                            }
                        }
                        Controls.TextField {
                            Layout.preferredWidth: root.numW
                            placeholderText: "Track"
                            horizontalAlignment: TextInput.AlignHCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 9999 }
                            text: String(slot.model.trackNumber)
                            color: slot.model.duplicate ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                            onEditingFinished: {
                                const n = Number(text);
                                if (n > 0 && n !== slot.model.trackNumber)
                                    Roon.muse("albumizerSetTrack", { track: slot.model.oid, trackNumber: n });
                                else
                                    text = String(slot.model.trackNumber);
                            }
                        }
                        Controls.Label {
                            Layout.preferredWidth: root.durW
                            text: slot.model.duration
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Kirigami.Icon {
                            visible: root.narrow
                            source: "dialog-warning"
                            color: Kirigami.Theme.negativeTextColor
                            opacity: slot.model.duplicate ? 1 : 0
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: implicitWidth
                        }

                        Controls.Label {
                            visible: !root.narrow
                            Layout.fillWidth: true
                            Layout.preferredWidth: 3
                            text: slot.model.title
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            Layout.preferredWidth: root.narrow ? 1 : 2
                            Layout.columnSpan: root.narrow ? 4 : 1
                            text: slot.model.album + (root.narrow ? "  ·  " + slot.model.artist : "")
                            elide: Text.ElideRight
                            color: root.narrow ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                            font: root.narrow ? Ui.smallFont : Kirigami.Theme.defaultFont
                        }
                        Controls.Label {
                            visible: !root.narrow
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            text: slot.model.artist
                            elide: Text.ElideRight
                        }
                        Controls.ToolButton {
                            visible: !root.narrow
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                            enabled: slot.model.hasTags
                            opacity: slot.model.hasTags ? 1 : 0
                            icon.name: "documentinfo"
                            display: Controls.AbstractButton.IconOnly
                            text: "File tags"
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: root.tagsRequested(root.tagsOf(slot.model.oid), root.pathOf(slot.model.oid))
                        }
                    }
                    // File information: where the file is.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: root.narrow ? 0 : root.checkW + root.handleW + Kirigami.Units.smallSpacing * 2
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            visible: slot.model.duplicate && !root.narrow
                            source: "dialog-warning"
                            color: Kirigami.Theme.negativeTextColor
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: implicitWidth
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: slot.model.path
                            elide: Text.ElideMiddle
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            Controls.ToolTip.visible: ClientOptions.tooltips && pathHover.hovered
                            Controls.ToolTip.text: slot.model.path
                            HoverHandler { id: pathHover }
                        }
                    }
                }
            }
        }
    }
}
