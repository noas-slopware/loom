import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Settings > Library > "Un-merge artists" / "Un-merge compositions" (component_unmerge_artist_settings and
// component_unmerge_composition_settings): a filter box and the merges made by editing, source then target with
// a link "Unmerge" per row. libraryMappingsLoad {what} fills libraryMappings.artists / .works; unmerge {kind, sources}
// removes a mapping and loomd sends the list again.
Kirigami.ScrollablePage {
    id: page
    // "artist" or "work".
    property string kind: "artist"
    property var navArgs: ({})
    readonly property bool artists: kind !== "work"
    readonly property var mp: Roon.libraryMappings || ({})
    readonly property var all: (artists ? mp.artists : mp.works) || []
    readonly property bool loading: mp.loading === (artists ? "artists" : "works")
    readonly property bool failed: mp.failed === (artists ? "artists" : "works")
    readonly property string needle: filterField.text.trim().toLowerCase()
    readonly property var rows: needle === "" ? all : all.filter(r => nameOf(r.source).toLowerCase().indexOf(needle) >= 0 || nameOf(r.target).toLowerCase().indexOf(needle) >= 0)

    title: artists ? "Un-merge artists" : "Un-merge compositions"
    function nameOf(side) { return side ? (side.name || side.title || "") : ""; }
    function reload() { Roon.muse("libraryMappingsLoad", { what: artists ? "artists" : "works" }); }
    Component.onCompleted: reload()
    Component.onDestruction: Roon.muse("libraryMappingsClear")

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: RowLayout {
            Controls.Label {
                Layout.leftMargin: Kirigami.Units.smallSpacing
                Layout.fillWidth: true
                text: page.artists ? "This allows you to un-merge artists previously merged via editing." : "This allows you to un-merge works previously merged via editing."
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
                visible: !page.compact
            }
            Kirigami.SearchField {
                id: filterField
                Layout.fillWidth: page.compact
                Layout.rightMargin: Kirigami.Units.smallSpacing
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                placeholderText: page.artists ? "Filter artists" : "Filter compositions"
            }
        }
    }
    readonly property bool compact: width < Kirigami.Units.gridUnit * 30

    ListView {
        id: list
        currentIndex: -1
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.rows
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            hoverEnabled: false
            down: false
            required property int index
            // One column (a phone): a rule between two merges, so a row's Unmerge doesn't read as the start of the next one.
            Kirigami.Separator {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: row.leftPadding; rightMargin: row.rightPadding }
                visible: page.width <= Kirigami.Units.gridUnit * 38 && row.index < list.count - 1
            }
            contentItem: RowLayout {
                readonly property bool wide: page.width > Kirigami.Units.gridUnit * 38
                spacing: Kirigami.Units.largeSpacing
                GridLayout {
                    Layout.fillWidth: true
                    columns: parent.wide ? 3 : 1
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.smallSpacing
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        spacing: Kirigami.Units.largeSpacing
                        Loader {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                            Layout.preferredHeight: Layout.preferredWidth
                            sourceComponent: page.artists ? avatar : cover
                            onLoaded: item.side = row.modelData.source
                        }
                        Controls.Label { Layout.fillWidth: true; text: page.nameOf(row.modelData.source); wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
                    }
                    Kirigami.Icon {
                        Layout.leftMargin: parent.parent.wide ? 0 : (Kirigami.Units.gridUnit * 2.5 - Kirigami.Units.iconSizes.smallMedium) / 2
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                        source: parent.parent.wide ? "go-next" : "go-down"
                        color: Kirigami.Theme.disabledTextColor
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        spacing: Kirigami.Units.largeSpacing
                        Loader {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                            Layout.preferredHeight: Layout.preferredWidth
                            sourceComponent: page.artists ? avatar : cover
                            onLoaded: item.side = row.modelData.target
                        }
                        Controls.Label { Layout.fillWidth: true; text: page.nameOf(row.modelData.target); wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
                    }
                }
                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: "Unmerge"
                    flat: true
                    icon.name: "edit-undo"
                    onClicked: Roon.muse("unmerge", { kind: page.artists ? "artist" : "work", sources: [row.modelData.source.oid] })
                }
            }
        }
        Controls.BusyIndicator { anchors.centerIn: parent; running: page.loading; visible: running }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !page.loading && page.rows.length === 0
            text: page.failed ? "Roon couldn't load the list." : page.needle !== "" ? "Nothing matches the filter." : page.artists ? "No artists are merged." : "No compositions are merged."
        }
    }

    Component {
        id: avatar
        PersonAvatar {
            property var side
            name: side ? (side.name || "") : ""
            imageKey: side ? (side.image || "") : ""
            requestSize: 120
        }
    }
    Component {
        id: cover
        CoverImage {
            property var side
            imageKey: side ? (side.image || "") : ""
            requestSize: 120
        }
    }
}
