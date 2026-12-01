import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "View parts..." (win_queue_parts) for a queue row that is a recording of several tracks: the work, its cover,
// composers and performers, then one row per part with its performers and length ("Unavailable" / "Corrupt" in red,
// the part that plays marked). A part's click menu is the queue row's without Remove: Play this now / Play from here.
// Roon.queueParts = { id, loading, gone?, title, image, composers, performers, parts: [{ id, trackOid, title, mainPerformers,
// length, available, corrupt, playing }] } follows the queue while it is open; closing sends queuePartsClear.
SheetDialog {
    id: root
    readonly property var info: Roon.queueParts || ({})
    readonly property var parts: info.parts || []
    property string asked: ""

    function openFor(id) {
        asked = String(id);
        Roon.muse("queueParts", { id: asked });
        open();
    }

    // Shot hook: a part's click menu (the first part).
    function shotMenu() { shotTimer.restart(); }

    title: info.title || "Parts"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]
    onClosed: { asked = ""; Roon.muse("queuePartsClear"); }
    ColumnLayout {
        spacing: 0
        Timer {
            id: shotTimer
            interval: 1500
            onTriggered: { const it = list.itemAtIndex(0); if (it) it.clicked(); }
        }
        // The item left the queue: nothing to show any more.
        Connections {
            target: Roon
            function onQueuePartsChanged() { if (root.opened && !!(Roon.queueParts || ({})).gone) root.close(); }
        }

        SheetMenu {
            id: partMenu
            property string pid: ""
            property bool playing: false
            property bool available: true
            Controls.MenuItem {
                text: "Play this now"
                icon.name: "media-playback-start"
                enabled: partMenu.available
                visible: !partMenu.playing
                height: visible ? implicitHeight : 0
                onTriggered: Roon.itemAction("queuePart", partMenu.pid, "playNow", {})
            }
            Controls.MenuItem {
                text: "Play from here"
                icon.name: "media-seek-forward"
                enabled: partMenu.available
                onTriggered: Roon.itemAction("queuePart", partMenu.pid, "playFromHere", {})
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                Layout.preferredHeight: Kirigami.Units.gridUnit * 5
                imageKey: root.info.image || ""
                requestSize: 240
                fallbackIcon: "view-media-track"
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: Kirigami.Units.smallSpacing
                CreditLine { Layout.fillWidth: true; visible: (root.info.composers || []).length > 0; label: "Composed by"; people: root.info.composers || []; wrapMode: Text.Wrap; maximumLineCount: 2 }
                CreditLine { Layout.fillWidth: true; visible: (root.info.performers || []).length > 0; label: "Performed by"; people: root.info.performers || []; wrapMode: Text.Wrap; maximumLineCount: 3 }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!root.info.loading && root.parts.length === 0
            running: visible
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 22, contentHeight)
            clip: true
            model: root.parts
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: part
                required property var modelData
                readonly property bool usable: !!modelData.available && !modelData.corrupt
                width: ListView.view.width
                implicitHeight: Math.max(Kirigami.Units.gridUnit * 2.75, implicitContentHeight + topPadding + bottomPadding)
                highlighted: !!modelData.playing
                onClicked: {
                    partMenu.pid = String(modelData.id);
                    partMenu.playing = !!modelData.playing;
                    partMenu.available = part.usable;
                    partMenu.popup(part, Math.max(0, part.width - Kirigami.Units.gridUnit * 13), part.height);
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        Layout.alignment: Qt.AlignVCenter
                        NowPlayingBars { anchors.centerIn: parent; visible: !!part.modelData.playing; color: part.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.highlightColor }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: part.modelData.title || ""
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            color: part.highlighted ? Kirigami.Theme.highlightedTextColor : part.usable ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }
                        CreditLine {
                            Layout.fillWidth: true
                            visible: (part.modelData.mainPerformers || []).length > 0
                            label: "Performed by"
                            people: part.modelData.mainPerformers || []
                            font: Ui.smallFont
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                    }
                    Controls.Label {
                        visible: !part.usable
                        text: !part.modelData.available ? "Unavailable" : "Corrupt"
                        color: Kirigami.Theme.negativeTextColor
                        font: Ui.smallFont
                    }
                    Controls.Label {
                        visible: !!part.modelData.length
                        text: Ui.formatTime(part.modelData.length)
                        color: part.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
    }
}
