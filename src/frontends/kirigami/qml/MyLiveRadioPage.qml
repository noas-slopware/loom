import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// My Live Radio: the stations she has in her library. A click plays one. Empty: Roon's card
// "You have no radio stations" with Browse Live Radio.
Kirigami.ScrollablePage {
    id: pg
    title: "My Live Radio"
    property var navArgs: ({})
    function reload() { Roon.loadList("myliveradio"); }

    actions: [
        Kirigami.Action {
            icon.name: "list-add"
            text: "Add station"
            onTriggered: addOrBrowse.open()
        }
    ]

    // Roon's dialog_add_or_browse: browse the Live Radio browser, or add a station by its stream URL (the form below).
    function shotChooser() { addOrBrowse.open(); }
    SheetDialog {
        id: addOrBrowse
        title: "Add station"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: 0
            Controls.ItemDelegate {
                Layout.fillWidth: true
                onClicked: { addOrBrowse.close(); if (Router.window) Router.window.showPage("liveradio", ""); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon { source: "radio"; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Layout.preferredWidth }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: "Live Radio browser"; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                        Controls.Label { Layout.fillWidth: true; text: "Browse hundreds of stations in the Live Radio browser."; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                    }
                }
            }
            Kirigami.Separator { Layout.fillWidth: true }
            Controls.ItemDelegate {
                Layout.fillWidth: true
                onClicked: { addOrBrowse.close(); addStationDialog.open(); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon { source: "list-add"; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Layout.preferredWidth }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: "Manually add station"; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                        Controls.Label { Layout.fillWidth: true; text: "Enter the URL of any internet radio stream in MP3, AAC, or FLAC format. You can also enter links to TuneIn stations."; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                    }
                }
            }
        }
    }

    SheetDialog {
        id: addStationDialog
        title: "Add station"
        preferredWidth: Kirigami.Units.gridUnit * 24
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAboutToShow: {
            stationUrlField.text = "";
            stationNameField.text = "";
            stationDescField.text = "";
            stationUrlField.forceActiveFocus();
        }
        onAccepted: {
            if (stationUrlField.text.trim() !== "")
                Roon.addRadioStation(stationNameField.text, stationUrlField.text, stationDescField.text);
        }
        Kirigami.FormLayout {
            Controls.TextField {
                id: stationUrlField
                Kirigami.FormData.label: "Stream URL:"
                placeholderText: "https://… (MP3, AAC, FLAC, M3U, PLS, TuneIn)"
                Layout.fillWidth: true
            }
            Controls.TextField {
                id: stationNameField
                Kirigami.FormData.label: "Name:"
                placeholderText: "Optional"
                Layout.fillWidth: true
            }
            Controls.TextField {
                id: stationDescField
                Kirigami.FormData.label: "Description:"
                placeholderText: "Optional"
                Layout.fillWidth: true
            }
        }
    }

    readonly property var rows: Roon.list("myliveradio")
    RowSnapshot { id: snap; rows: pg.rows; filter: filterField.text; fields: ["title", "subtitle", "detail"] }

    Component.onCompleted: reload()
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
    }

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        visible: pg.rows.count > 0
        contentItem: RowLayout {
            Controls.Label {
                Layout.leftMargin: Kirigami.Units.smallSpacing
                text: Ui.plural(pg.rows.count, "station")
                color: Kirigami.Theme.disabledTextColor
            }
            Item { Layout.fillWidth: true }
            Kirigami.SearchField {
                id: filterField
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                placeholderText: "Filter"
            }
        }
    }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        clip: true
        model: snap.items
        boundsBehavior: Flickable.StopAtBounds
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            onPressed: hold.consumed = false
            onClicked: if (!hold.consumed) Roon.activateRow(modelData)
            ContextTrigger {
                id: hold
                menuKind: "station"
                menuOid: row.modelData.oid || ""
                menuHint: ({ context: "stationPage", key: row.modelData.key || "", title: row.modelData.title || "", subtitle: row.modelData.subtitle || "", image: row.modelData.image || "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.8
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: row.modelData.image || ""
                    requestSize: 120
                    fallbackIcon: "radio"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.title || ""; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [row.modelData.subtitle, row.modelData.detail].filter(s => !!s).join(", ")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: Router.window.openContextMenu("station", row.modelData.oid || "", { context: "stationPage", key: row.modelData.key || "", title: row.modelData.title || "", subtitle: row.modelData.subtitle || "", image: row.modelData.image || "" })
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Kirigami.Icon {
                    source: "media-playback-start"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Layout.preferredWidth
                    color: Kirigami.Theme.highlightColor
                    isMask: true
                }
            }
        }

        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: pg.rows.count === 0 && pg.rows.loading
            running: visible
        }

        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.rows.count === 0 && !pg.rows.loading
            iconName: "radio"
            text: "You have no radio stations"
            actionText: "Browse Live Radio"
            actionIcon: "radio"
            onAction: root.showPage("liveradio")
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: pg.rows.count > 0 && snap.items.length === 0
            text: "Nothing matches “" + filterField.text + "”"
            icon.name: "edit-find"
        }
    }
}
