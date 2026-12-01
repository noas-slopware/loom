import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The first two phases of Roon's metadata wizard: AutoFind ("Automatically detecting your album", the albums found by the
// files' track layout) and Search ("Manually search for your album", Artist and Album fields, "Use file tag info", results
// with the columns Artist, Album and Release year). `picked` is the album oid chosen in the list ("Next" sends it).
ColumnLayout {
    id: root
    property var info: ({})
    property string picked: ""
    property bool narrow: false
    readonly property bool searching: info.mode === "search"
    readonly property bool busy: info.status === "InProgress"
    readonly property var rows: info.list && info.list.length !== undefined ? Array.from(info.list) : []

    spacing: Kirigami.Units.smallSpacing

    function search() {
        Roon.muse("identifySearch", { album: albumField.text.trim(), artist: artistField.text.trim() });
    }
    // The fields follow the hints (Use file tag info rewrites them).
    function syncFields() {
        albumField.text = info.albumHint || "";
        artistField.text = info.artistHint || "";
    }
    onInfoChanged: {
        if ((info.albumHint || "") !== albumField.hintShown || (info.artistHint || "") !== artistField.hintShown) {
            albumField.hintShown = info.albumHint || "";
            artistField.hintShown = info.artistHint || "";
            syncFields();
        }
    }
    Component.onCompleted: { albumField.hintShown = info.albumHint || ""; artistField.hintShown = info.artistHint || ""; syncFields(); }

    // Column widths shared by the header and the rows.
    readonly property real yearW: Kirigami.Units.gridUnit * 7
    readonly property real coverW: Kirigami.Units.gridUnit * 2.6
    function textW(total) { return Math.max(0, total - coverW - yearW - Kirigami.Units.largeSpacing * 4); }

    // ---- AutoFind
    RowLayout {
        Layout.fillWidth: true
        visible: !root.searching
        spacing: Kirigami.Units.largeSpacing
        Controls.BusyIndicator { visible: root.busy; running: visible; implicitWidth: Kirigami.Units.iconSizes.medium; implicitHeight: implicitWidth }
        Kirigami.Heading { Layout.fillWidth: true; level: 3; wrapMode: Text.Wrap; text: "Automatically detecting your album" }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: !root.searching && !root.busy && !root.info.error && root.rows.length > 0
        wrapMode: Text.Wrap
        text: "Please check if your album is below. If so, select it to continue."
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !root.searching && !!root.info.error
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Kirigami.Theme.negativeTextColor; text: root.info.error || "" }
        Kirigami.LinkButton {
            text: "Manually search for album"
            onClicked: Roon.muse("identifySearch", { album: root.info.albumHint || "", artist: root.info.artistHint || "" })
        }
    }

    // ---- Search
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.searching
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { Layout.fillWidth: true; level: 3; wrapMode: Text.Wrap; text: "Manually search for your album" }
        Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Give us some clues to help find your album." }
        GridLayout {
            Layout.fillWidth: true
            columns: root.narrow ? 1 : 3
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.smallSpacing
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: "Artist"; font.weight: Font.DemiBold }
                Controls.TextField {
                    id: artistField
                    property string hintShown: ""
                    Layout.fillWidth: true
                    onAccepted: root.search()
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: "Album"; font.weight: Font.DemiBold }
                Controls.TextField {
                    id: albumField
                    property string hintShown: ""
                    Layout.fillWidth: true
                    onAccepted: root.search()
                }
            }
            Controls.Button {
                Layout.alignment: Qt.AlignBottom
                text: "Search"
                icon.name: "edit-find"
                enabled: !root.busy
                onClicked: root.search()
            }
        }
        Controls.CheckBox {
            text: "Use file tag info"
            checked: !!root.info.useFileTags
            onToggled: Roon.muse("identifyUseFileTags", { on: checked })
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.busy
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { running: parent.visible; implicitWidth: Kirigami.Units.iconSizes.medium; implicitHeight: implicitWidth }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.searching && !!root.info.error
            wrapMode: Text.Wrap
            color: root.info.error === "Search for an album or artist." || root.info.error === "No results found." ? Kirigami.Theme.textColor : Kirigami.Theme.negativeTextColor
            text: root.info.error || ""
        }
    }

    // ---- The albums (both phases)
    Kirigami.Separator { Layout.fillWidth: true; visible: root.rows.length > 0 }
    // Column captions (a phone shows the row's own two lines).
    RowLayout {
        Layout.fillWidth: true
        visible: root.rows.length > 0 && !root.narrow
        Layout.leftMargin: Kirigami.Units.smallSpacing
        spacing: Kirigami.Units.largeSpacing
        Item { implicitWidth: root.coverW }
        Controls.Label { Layout.preferredWidth: root.textW(root.width) * 0.4; text: "Artist"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
        Controls.Label { Layout.preferredWidth: root.textW(root.width) * 0.6; text: "Album"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
        Controls.Label { Layout.preferredWidth: root.yearW; text: "Release year"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
    }
    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: root.rows.length > 0
        clip: true
        model: root.rows
        Controls.ScrollBar.vertical: Controls.ScrollBar {}
        delegate: Controls.ItemDelegate {
            id: albumRow
            required property var modelData
            width: ListView.view.width
            leftPadding: Kirigami.Units.smallSpacing
            rightPadding: Kirigami.Units.smallSpacing
            highlighted: root.picked === String(modelData.oid)
            onClicked: root.picked = String(modelData.oid)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    imageKey: albumRow.modelData.image || ""
                    requestSize: 96
                    Layout.preferredWidth: root.coverW
                    Layout.preferredHeight: root.coverW
                }
                // Wide: the three columns. Narrow: title, then artist and year.
                Controls.Label {
                    visible: !root.narrow
                    Layout.preferredWidth: root.textW(list.width) * 0.4
                    Layout.alignment: Qt.AlignVCenter
                    text: albumRow.modelData.performedBy || ""
                    elide: Text.ElideRight
                }
                Controls.Label {
                    visible: !root.narrow
                    Layout.preferredWidth: root.textW(list.width) * 0.6
                    Layout.alignment: Qt.AlignVCenter
                    text: albumRow.modelData.title || ""
                    elide: Text.ElideRight
                }
                Controls.Label {
                    visible: !root.narrow
                    Layout.preferredWidth: root.yearW
                    Layout.alignment: Qt.AlignVCenter
                    text: albumRow.modelData.year ? String(albumRow.modelData.year) : ""
                    color: Kirigami.Theme.disabledTextColor
                }
                ColumnLayout {
                    visible: root.narrow
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: albumRow.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (albumRow.modelData.performedBy || "") + (albumRow.modelData.year ? "  " + albumRow.modelData.year : "")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Item { visible: !root.narrow; Layout.fillWidth: true }
            }
        }
    }
    Item { Layout.fillHeight: true; visible: root.rows.length === 0 }
}
