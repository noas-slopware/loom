import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's improver overlay (DT-114, improver_overlay_borders): "Improve" with a Select drop-down ("Select all" /
// "Select none"), every improvement of the chosen kind as a row with its label ("Duplicate track will be
// removed", "Missing track found", "Upgrade quality", "Matched to library"), arrows to the next and previous
// improved item, and "Save 1 improvement" / "Save N improvements" (commitImprovements). Leaves itself when
// there is nothing to improve.
SheetDialog {
    id: root
    property string playlistOid: ""
    property string improver: ""            // MatchUnavailable | UpgradeQuality | RemoveDuplicates | MatchToLibrary
    property var chosen: ({})               // improved item id -> true

    readonly property var found: (Roon.playlistImproverItems && Roon.playlistImproverItems.oid === playlistOid) ? Roon.playlistImproverItems : ({})
    readonly property var items: (found.items || []).filter(i => improver === "" || i.improver === improver)
    readonly property int count: items.filter(i => chosen[i.id]).length

    function openFor(oid, type) {
        playlistOid = oid;
        improver = type || "";
        chosen = ({});
        Roon.muse("playlistImproverItems", { oid: oid });
        open();
    }
    function setAll(on) {
        const c = {};
        if (on)
            for (const i of items)
                c[i.id] = true;
        chosen = c;
    }
    function toggle(id) {
        const c = Object.assign({}, chosen);
        if (c[id]) delete c[id]; else c[id] = true;
        chosen = c;
    }
    function step(dir) {
        const n = items.length;
        if (n === 0)
            return;
        const from = list.indexAt(list.contentX + 1, list.contentY + 1);
        list.positionViewAtIndex(Math.max(0, Math.min(n - 1, (from < 0 ? 0 : from) + dir)), ListView.Beginning);
    }
    // Everything starts selected, once the rows have arrived.
    onItemsChanged: if (opened && Object.keys(chosen).length === 0 && items.length > 0 && !userCleared) setAll(true)
    property bool userCleared: false
    // Nothing (left) to improve: the overlay goes.
    onFoundChanged: if (opened && found.loading === false && items.length === 0) close()
    onOpened: { userCleared = false; if (items.length > 0) setAll(true); }
    // Screenshot hook: clear the first row to show a partial selection.
    function shotSome() { toggle(items.length > 0 ? items[0].id : ""); }

    title: "Improve"
    preferredWidth: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.count === 1 ? "Save 1 improvement" : "Save " + root.count + " improvements"
            icon.name: "document-save"
            enabled: root.count > 0
            onTriggered: {
                Roon.muse("commitImprovements", { oid: root.playlistOid, items: root.items.filter(i => root.chosen[i.id]).map(i => i.id) });
                root.close();
            }
        }
    ]

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            Controls.ToolButton {
                id: selectButton
                text: "Select"
                icon.name: "edit-select-all"
                Accessible.role: Accessible.ButtonMenu
                onClicked: selectMenu.popup(selectButton, 0, selectButton.height)
                SheetMenu {
                    id: selectMenu
                    Controls.MenuItem { text: "Select all"; onTriggered: { root.userCleared = false; root.setAll(true); } }
                    Controls.MenuItem { text: "Select none"; onTriggered: { root.userCleared = true; root.setAll(false); } }
                }
            }
            Item { Layout.fillWidth: true }
            Controls.ToolButton {
                icon.name: "go-up"
                text: "Previous improvement"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.step(-1)
            }
            Controls.ToolButton {
                icon.name: "go-down"
                text: "Next improvement"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.step(1)
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !!root.found.loading && root.items.length === 0
            running: visible
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 24, Math.max(Kirigami.Units.gridUnit * 5, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.items
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: item
                required property var modelData
                width: ListView.view.width
                highlighted: !!root.chosen[modelData.id]
                onClicked: { root.userCleared = true; root.toggle(modelData.id); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.CheckBox {
                        checked: !!root.chosen[item.modelData.id]
                        focusPolicy: Qt.NoFocus
                        onClicked: { root.userCleared = true; root.toggle(item.modelData.id); }
                    }
                    CoverImage {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.large
                        Layout.preferredHeight: Kirigami.Units.iconSizes.large
                        imageKey: (item.modelData.new || item.modelData.old || {}).image || ""
                        requestSize: 120
                        fallbackIcon: "media-optical-audio"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: (item.modelData.old || item.modelData.new || {}).title || ""
                            elide: Text.ElideRight
                            color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: (item.modelData.old || item.modelData.new || {}).subtitle || ""
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!item.modelData.new && !!item.modelData.old
                            text: "-> " + ((item.modelData.new || {}).detail || (item.modelData.new || {}).title || "")
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                    Controls.Label {
                        text: item.modelData.label || ""
                        color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.positiveTextColor
                        font: Ui.smallFont
                    }
                }
            }
        }
    }
}
