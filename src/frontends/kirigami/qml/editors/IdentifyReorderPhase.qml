import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The last phase of Roon's metadata wizard: "We found N different editions of This album", the edition card with "x of y",
// "Let's make sure everything is in order", and the rows that match the files with the edition's metadata tracks.
Flickable {
    id: root
    property var info: ({})
    property bool narrow: false
    readonly property var editions: info.editions && info.editions.length !== undefined ? Array.from(info.editions) : []
    readonly property int selected: info.selected || 0
    readonly property var edition: selected >= 0 && selected < editions.length ? editions[selected] : null
    readonly property var rowList: info.rows && info.rows.length !== undefined ? Array.from(info.rows) : []
    signal tagsRequested(var tags, string title)
    readonly property bool busy: info.status === "InProgress"

    readonly property real discW: Kirigami.Units.gridUnit * 4
    readonly property real trackW: Kirigami.Units.gridUnit * 4

    clip: true
    contentWidth: width
    contentHeight: col.implicitHeight
    boundsBehavior: Flickable.StopAtBounds
    Controls.ScrollBar.vertical: Controls.ScrollBar {}

    function tagsOf(file) { return file ? (file.fileTags || file.tags || []) : []; }

    ColumnLayout {
        id: col
        width: root.width - Kirigami.Units.gridUnit
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            visible: root.busy
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { running: parent.visible; implicitWidth: Kirigami.Units.iconSizes.medium; implicitHeight: implicitWidth }
            Controls.Label { text: "Loading editions." }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !root.busy && root.editions.length === 0
            wrapMode: Text.Wrap
            text: root.info.status === "NotFound" ? "No results found." : (root.info.error || "")
            color: Kirigami.Theme.negativeTextColor
        }
        Kirigami.Heading {
            Layout.fillWidth: true
            visible: !!root.info.header
            level: 3
            wrapMode: Text.Wrap
            text: root.info.header || ""
        }

        // The edition card.
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            visible: root.edition !== null
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (root.edition && root.edition.releaseTitle) || (root.info.chosen && root.info.chosen.title) || ""
                        font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!(root.edition && root.edition.performedBy)
                        text: root.edition ? root.edition.performedBy : ""
                        wrapMode: Text.Wrap
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.edition ? [root.edition.releaseDate, root.edition.labels, root.edition.format].filter(s => !!s).join("  ·  ") : ""
                        wrapMode: Text.Wrap
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                RowLayout {
                    visible: root.editions.length > 1
                    spacing: 0
                    Controls.ToolButton {
                        icon.name: "go-previous"
                        display: Controls.AbstractButton.IconOnly
                        text: "Previous edition"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("identifyEdition", { index: root.selected - 1 })
                    }
                    Controls.Label { text: (root.selected + 1) + " of " + root.editions.length }
                    Controls.ToolButton {
                        icon.name: "go-next"
                        display: Controls.AbstractButton.IconOnly
                        text: "Next edition"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("identifyEdition", { index: root.selected + 1 })
                    }
                }
            }
        }

        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: root.rowList.length > 0
            level: 3
            wrapMode: Text.Wrap
            text: "Let's make sure everything is in order"
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.rowList.length > 0
            wrapMode: Text.Wrap
            font.weight: Font.DemiBold
            text: "Match your files with the correct metadata track"
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.rowList.length > 0
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "If you have files on the right side that don't match with anything on the left side, adding a row can help you fix up the album."
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !!root.info.mismatchText
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon { source: "dialog-warning"; color: Kirigami.Theme.neutralTextColor; implicitWidth: Kirigami.Units.iconSizes.small; implicitHeight: implicitWidth }
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: root.info.mismatchText || ""; color: Kirigami.Theme.neutralTextColor }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.info.error && root.editions.length > 0
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: root.info.error || ""
        }
        // Column captions.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: root.rowList.length > 0 && !root.narrow
            spacing: Kirigami.Units.largeSpacing
            Item { implicitWidth: Kirigami.Units.iconSizes.small }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: Kirigami.Units.largeSpacing
                Controls.Label { Layout.preferredWidth: root.discW; text: "Disc"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.preferredWidth: root.trackW; text: "Track"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.fillWidth: true; text: "Title"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
            }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: 1; text: "File"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.rowList
            delegate: ColumnLayout {
            id: row
            required property var modelData
            required property int index
            readonly property var track: modelData.track || null
            readonly property var file: modelData.file || null
            readonly property var editable: modelData.editable || null
            readonly property var tags: root.tagsOf(file)
            readonly property bool unmatched: !track || !file
            Layout.fillWidth: true
            spacing: 0

            GridLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                columns: root.narrow ? 2 : 3
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.smallSpacing

                Kirigami.Icon {
                    source: "dialog-warning"
                    color: Kirigami.Theme.neutralTextColor
                    opacity: row.unmatched ? 1 : 0
                    implicitWidth: Kirigami.Units.iconSizes.small
                    implicitHeight: implicitWidth
                    Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
                }

                // The metadata side: Disc, Track, Title. A row with no metadata track has fields to type into.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: Kirigami.Units.largeSpacing
                    Controls.Label {
                        visible: row.track !== null
                        Layout.preferredWidth: root.discW
                        text: row.track ? String(row.track.mediaNumber) : ""
                    }
                    Controls.Label {
                        visible: row.track !== null
                        Layout.preferredWidth: root.trackW
                        text: row.track ? String(row.track.trackNumber) : ""
                    }
                    Controls.Label {
                        visible: row.track !== null
                        Layout.fillWidth: true
                        text: row.track ? (row.track.title || "Untitled") : ""
                        elide: Text.ElideRight
                    }
                    Controls.TextField {
                        visible: row.track === null
                        Layout.preferredWidth: root.discW
                        placeholderText: "Disc"
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1 }
                        text: row.editable && row.editable.mediaNumber !== null && row.editable.mediaNumber !== undefined ? String(row.editable.mediaNumber) : ""
                        onEditingFinished: if (text !== "") Roon.muse("identifyEditRow", { row: row.index, mediaNumber: Number(text) })
                    }
                    Controls.TextField {
                        visible: row.track === null
                        Layout.preferredWidth: root.trackW
                        placeholderText: "Track"
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1 }
                        text: row.editable && row.editable.trackNumber !== null && row.editable.trackNumber !== undefined ? String(row.editable.trackNumber) : ""
                        onEditingFinished: if (text !== "") Roon.muse("identifyEditRow", { row: row.index, trackNumber: Number(text) })
                    }
                    Controls.TextField {
                        visible: row.track === null
                        Layout.fillWidth: true
                        placeholderText: "Untitled"
                        text: row.editable && row.editable.title ? String(row.editable.title) : ""
                        onEditingFinished: Roon.muse("identifyEditRow", { row: row.index, title: text })
                    }
                }

                // The file side: path, length (red when it is 5 s or more off), up and down, tags.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.columnSpan: root.narrow ? 2 : 1
                    spacing: Kirigami.Units.smallSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.file ? (row.file.filename || row.file.path || "") : ""
                            elide: Text.ElideMiddle
                            Controls.ToolTip.visible: ClientOptions.tooltips && (fileHover.hovered && !!row.file)
                            Controls.ToolTip.text: row.file ? (row.file.path || "") : ""
                            HoverHandler { id: fileHover }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.file
                            text: row.file ? (row.file.path || "") : ""
                            elide: Text.ElideMiddle
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                    Controls.Label {
                        visible: !!row.file
                        text: row.file ? Ui.formatTime(row.file.length) : ""
                        color: row.modelData.badLength ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                        font.weight: row.modelData.badLength ? Font.DemiBold : Font.Normal
                    }
                    Controls.ToolButton {
                        visible: row.tags.length > 0
                        icon.name: "documentinfo"
                        display: Controls.AbstractButton.IconOnly
                        text: "File tags"
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: root.tagsRequested(row.tags, row.file.path || "")
                    }
                    Controls.ToolButton {
                        icon.name: "go-up"
                        display: Controls.AbstractButton.IconOnly
                        text: "Move file up"
                        enabled: !!row.file && row.index > 0
                        opacity: row.file ? 1 : 0
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("identifyMoveFile", { from: row.index, to: row.index - 1 })
                    }
                    Controls.ToolButton {
                        icon.name: "go-down"
                        display: Controls.AbstractButton.IconOnly
                        text: "Move file down"
                        enabled: !!row.file && row.index < root.rowList.length - 1
                        opacity: row.file ? 1 : 0
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("identifyMoveFile", { from: row.index, to: row.index + 1 })
                    }
                }
            }
            Kirigami.Separator { Layout.fillWidth: true; opacity: 0.6 }
        }
        }
        ColumnLayout {
                Layout.fillWidth: true
            visible: root.rowList.length > 0
            Controls.Button {
                Layout.alignment: Qt.AlignLeft
                Layout.topMargin: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                text: "Add row"
                icon.name: "list-add"
                onClicked: Roon.muse("identifyAddRow")
            }
        }
    }
}
