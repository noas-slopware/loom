import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Settings > Library > "Genre mappings" (component_edit_genre_mappings): "Edit genre mappings", a help button
// ("Genre mapping"), "Filter genres", the columns "Genres from your files" and "Genres in Roon", one row per genre of the
// files with the Roon genre it maps to ("Hidden" when it maps to none; a changed one in the highlight colour) and "Edit".
// libraryMappingsLoad {what: "genres"} fills libraryMappings.genres [{fileGenre, genre, hidden, edited}].
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    readonly property var mp: Roon.libraryMappings || ({})
    readonly property var all: mp.genres || []
    readonly property bool loading: mp.loading === "genres"
    readonly property bool failed: mp.failed === "genres"
    readonly property string needle: filterField.text.trim().toLowerCase()
    readonly property var rows: needle === "" ? all : all.filter(r => (r.fileGenre || "").toLowerCase().indexOf(needle) >= 0 || (r.genre ? r.genre.name : "").toLowerCase().indexOf(needle) >= 0)
    readonly property bool wide: width > Kirigami.Units.gridUnit * 34

    title: "Edit genre mappings"
    function reload() { Roon.muse("libraryMappingsLoad", { what: "genres" }); }
    // Screenshot hooks.
    function shotHelp() { help.open(); }
    property bool editWanted: false
    onAllChanged: if (editWanted && all.length > 1) { editWanted = false; editDialog.openFor(all[1]); }
    function shotEdit() { if (all.length > 1) editDialog.openFor(all[1]); else editWanted = true; }
    Component.onCompleted: reload()
    Component.onDestruction: Roon.muse("libraryMappingsClear")

    actions: [
        Kirigami.Action { icon.name: "help-contents"; text: "Help"; displayHint: Kirigami.DisplayHint.IconOnly; onTriggered: help.open() }
    ]

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: RowLayout {
            Kirigami.SearchField {
                id: filterField
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.rightMargin: Kirigami.Units.smallSpacing
                placeholderText: "Filter genres"
            }
        }
    }

    ListView {
        id: list
        currentIndex: -1
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.rows
        header: Controls.ItemDelegate {
            width: list.width
            visible: page.wide
            height: visible ? implicitHeight : 0
            hoverEnabled: false
            down: false
            contentItem: GridLayout {
                columns: 4
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: 0
                Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 1; text: "Genres from your files"; font.weight: Font.DemiBold }
                Item { Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium }
                Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 1; text: "Genres in Roon"; font.weight: Font.DemiBold }
                Controls.Button { text: "Edit"; flat: true; icon.name: "document-edit"; opacity: 0; enabled: false }
            }
        }
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            hoverEnabled: false
            down: false
            readonly property color tone: modelData.edited ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor
            contentItem: GridLayout {
                columns: page.wide ? 4 : 2
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: 0
                // Narrow: the file genre with the Roon genre under it, then Edit.
                ColumnLayout {
                    visible: !page.wide
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing / 2
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.fileGenre || ""; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "\u2192  " + (row.modelData.hidden || !row.modelData.genre ? "Hidden" : row.modelData.genre.name)
                        font.pointSize: Ui.smallFont.pointSize
                        font.italic: !!row.modelData.hidden
                        color: row.tone
                        elide: Text.ElideRight
                    }
                }
                Controls.Label { visible: page.wide; Layout.fillWidth: true; Layout.preferredWidth: 1; text: row.modelData.fileGenre || ""; elide: Text.ElideRight }
                Kirigami.Icon {
                    visible: page.wide
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Layout.preferredWidth
                    source: "go-next"
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Label {
                    visible: page.wide
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: row.modelData.hidden || !row.modelData.genre ? "Hidden" : row.modelData.genre.name
                    font.italic: !!row.modelData.hidden
                    color: row.tone
                    elide: Text.ElideRight
                }
                Controls.Button {
                    text: "Edit"
                    flat: true
                    icon.name: "document-edit"
                    onClicked: editDialog.openFor(row.modelData)
                }
            }
        }
        Controls.BusyIndicator { anchors.centerIn: parent; running: page.loading; visible: running }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !page.loading && page.rows.length === 0
            text: page.failed ? "Roon couldn't load the list." : page.needle !== "" ? "Nothing matches the filter." : "There are no genres in your files."
        }
    }

    GenreMappingDialog { id: editDialog }
    SheetDialog {
        id: help
        title: "Genre mapping"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 24; wrapMode: Text.Wrap; text: "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This ensures everything is organized properly." }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 24; wrapMode: Text.Wrap; textFormat: Text.StyledText; text: "These mappings only affect how your genres are displayed in Roon, and <b>Your files are not modified.</b>" }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 24; wrapMode: Text.Wrap; text: "Note that to see mapped Genres in Roon, you will need to choose \"Show Genres From File tags\" in Import settings." }
        }
    }
}
