import QtQuick
import QtQuick.Controls.Basic
import Loom

// Home's MORE on "What you've been listening to" (docs: Home statistics lists): the full lists "Your top artists" and
// "Your top releases" (50 each) and "Your top genres", each with its own period.
DDialog {
    id: root
    property string kind: "artists"
    readonly property var info: Roon.homeStatsMore || ({})
    readonly property bool mine: info.kind === kind
    readonly property var rows: mine ? (info.rows || []) : []
    readonly property var periodNames: ({ week: "Last week", month: "Last month", year: "Last year", alltime: "All time" })
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openGenre(string name)
    dialogWidth: 560
    heading: kind === "artists" ? "Your top artists" : kind === "albums" ? "Your top releases" : "Your top genres"
    onClosed: Roon.clearHomeStatsMore()
    function openFor(k) { kind = k; Roon.loadHomeStatsMore(k, ""); open(); }
    function hm(minutes) {
        const m = Math.round(minutes || 0);
        return m >= 60 ? Math.floor(m / 60) + "h " + (m % 60) + "m" : m + "m";
    }
    Row {
        spacing: Ui.spacingM
        DButton {
            id: periodBtn
            variant: "tonal"
            buttonHeight: Ui.buttonHeightXS
            text: root.periodNames[root.mine ? root.info.period : "week"] || "Last week"
            iconName: "arrow_drop_down"
            iconTrailing: true
            onClicked: periodMenu.open()
            DMenu {
                id: periodMenu
                y: periodBtn.height + Ui.spacingXS
                items: ((root.mine && root.info.periods) || ["week", "month", "year", "alltime"]).map(k => ({ text: root.periodNames[k] || k, icon: root.mine && k === root.info.period ? "check" : "", action: k }))
                onTriggered: a => Roon.loadHomeStatsMore(root.kind, a)
            }
        }
        StyledText { visible: root.mine && !!root.info.loading; anchors.verticalCenter: parent.verticalCenter; text: "Loading…"; color: Theme.onSurfaceVariant }
    }
    StyledText {
        visible: root.mine && !root.info.loading && root.rows.length === 0
        text: root.info.failed ? "Loom couldn't load this list." : "Nothing played in that time."
        color: Theme.onSurfaceVariant
    }
    Repeater {
        model: root.rows
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: parent.width
            height: 64
            first: index === 0
            last: index === root.rows.length - 1
            restColor: Theme.surfaceContainerLow
            onClicked: {
                root.close();
                if (root.kind === "artists") root.openArtist(modelData.key);
                else if (root.kind === "albums") root.openAlbum(modelData.key);
                else root.openGenre(modelData.title || modelData.name || "");
            }
            menuKind: !modelData.oid ? "" : root.kind === "artists" ? "artist" : root.kind === "albums" ? "album" : ""
            menuOid: modelData.oid || ""
            menuHint: ({ title: modelData.title || modelData.name || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key || "", round: root.kind === "artists" })
            Row {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingM
                StyledText { width: 28; anchors.verticalCenter: parent.verticalCenter; text: String(row.index + 1); horizontalAlignment: Text.AlignRight; color: Theme.onSurfaceVariant; font.features: { "tnum": 1 } }
                CoverArt {
                    width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    imageKey: row.modelData.image || ""
                    circle: root.kind === "artists"
                    radius: Theme.radius("s")
                    requestSize: 88
                    placeholderIcon: root.kind === "artists" ? "person" : root.kind === "genres" ? "category" : "album"
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 28 - 44 - Ui.spacingM * 2
                    Item {
                        width: parent.width; height: Math.max(nameT.height, timeT.height)
                        StyledText { id: nameT; width: parent.width - timeT.width - Ui.spacingS; text: row.modelData.title || row.modelData.name || ""; font.weight: Ui.fontWeightMedium }
                        StyledText { id: timeT; anchors.right: parent.right; text: root.hm(row.modelData.minutes); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    }
                    Rectangle {
                        width: parent.width; height: 6; radius: 3; color: Theme.secondaryContainer
                        Rectangle { width: parent.width * (row.modelData.minutes || 0) / Math.max(1, root.info.max || 1); height: parent.height; radius: 3; color: Theme.primary }
                    }
                }
            }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Done"; onClicked: root.close() } ]
}
