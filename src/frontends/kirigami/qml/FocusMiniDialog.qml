import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's mini-focus dialogs on small screens (dialog_albumbrowser_minifocus, dialog_artistbrowser_minifocus,
// dialog_composerbrowser_minifocus, dialog_workfocus, dialog_trackfocus; LB-39, LB-44, LB-50, LB-60, LB-69): "Focus"
// opens every column in a wrap panel with "Done". Albums and Tracks add the smart-playlist editor's "Sort by"
// dropdown first and, as the last item, "Create Smart Playlist". The Inspector columns sit under one Inspector header
// (LB-122's small-screen inspector: the number links, then the flags).
SheetDialog {
    id: root
    property string page: "albums"
    property var columns: []
    property var applied: []
    property var modes: ({})
    property var pinned: []
    readonly property bool editor: page === "albums" || page === "tracks"
    // Roon's dialog order for the album columns; other pages keep the order loomd sends.
    readonly property var albumOrder: ["format", "samplerate", "bitdepth", "channels", "mostplayed", "played", "rating", "added", "decade",
                                       "genres", "types", "other", "performers", "composers", "production", "labels", "storage",
                                       "inspector", "inspector2", "tags"]
    readonly property var sortOptions: Roon.sortOptions(page)
    readonly property var sortNow: Roon.sorts[page] || ({})
    signal valueClicked(var column, var value)
    signal moreClicked(var column)
    signal modeChosen(string column, string mode)
    signal createSmart

    title: "Focus"
    preferredWidth: Kirigami.Units.gridUnit * 36
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [doneAction]
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }

    FocusLayout {
        id: lay
        columns: root.columns
        pinned: root.pinned
        order: root.page === "albums" ? root.albumOrder : []
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            visible: root.editor && root.sortOptions.length > 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            Controls.Label { text: "Sort by"; color: Kirigami.Theme.disabledTextColor }
            Controls.ComboBox {
                id: sortBox
                Layout.fillWidth: true
                model: root.sortOptions
                textRole: "text"
                valueRole: "key"
                currentIndex: Math.max(0, root.sortOptions.findIndex(o => o.key === root.sortNow.key))
                onActivated: Roon.chooseSort(root.page, currentValue)
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.largeSpacing
            Repeater {
                model: lay.display
                delegate: FocusColumn {
                    required property var modelData
                    width: Math.min(Kirigami.Units.gridUnit * 14, Math.max(Kirigami.Units.gridUnit * 10, (parent.width - Kirigami.Units.largeSpacing) / 2))
                    disp: modelData
                    applied: root.applied
                    modes: root.modes
                    onValueClicked: (column, value) => root.valueClicked(column, value)
                    onMoreClicked: column => root.moreClicked(column)
                    onModeChosen: (column, mode) => root.modeChosen(column, mode)
                }
            }
        }

        Controls.Button {
            visible: root.editor && Roon.features.smartPlaylists
            Layout.alignment: Qt.AlignLeft
            Layout.margins: Kirigami.Units.smallSpacing
            icon.name: "media-playlist-append"
            text: "Create Smart Playlist"
            onClicked: root.createSmart()
        }
    }
}
