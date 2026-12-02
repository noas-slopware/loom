import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `albummetadata` column of the album page: Length, Type, Format (source, explicit mark, format), Dynamic range,
// Version, Released, Recorded, Added, then Rating (Local albums that are not shows), the Pick badge, Unidentified /
// Duplicate, and the "Images" row ("N Image(s)" opens the gallery, "N PDF(s)" the document picker).
// album: the loomd `album` prop. Small screens fold the same facts into one wrapped line (folded).
ColumnLayout {
    id: root
    property var album: ({})
    property bool folded: false
    signal openGallery
    signal openDocuments
    signal openRating(Item anchor)
    signal openUnidentified

    readonly property var a: album || ({})
    readonly property bool local: String(a.source || "local") === "local"
    readonly property var docs: a.documents || []
    readonly property int imageCount: Number(a.imageCount) || 0
    readonly property string recorded: {
        const s = a.recordingStartDate || "", e = a.recordingEndDate || "";
        if (!e)
            return "";
        return s && s !== e ? s + " - " + e : e;
    }
    readonly property var rows: [
        { label: "Length", value: a.lengthSeconds ? fmt.length(a.lengthSeconds) : "" },
        { label: "Type", value: a.typeLine || "" },
        { label: "Format", value: a.formatLong || a.formatName || a.formatString || "", format: true },
        { label: "Dynamic range", value: a.loudnessRange ? String(Math.round(a.loudnessRange)) : "" },
        { label: "Version", value: a.version || "" },
        { label: "Released", value: a.releaseDate || "" },
        { label: "Recorded", value: recorded },
        { label: "Added", value: a.added || "" }
    ].filter(r => r.value !== "")
    readonly property bool hasRating: local && !a.isShow && !!a.oid
    readonly property bool hasImages: a.available !== false && (imageCount > 0 || docs.length > 0)

    spacing: Kirigami.Units.smallSpacing
    AlbumFmt { id: fmt }

    // Narrow: the facts flow as short items ("16 minutes", "FLAC 44.1kHz 16bit", "Added 14 November 2026"). A joined
    // "A | B | C" string broke with a lone bar at the end of a line.
    Flow {
        visible: root.folded
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing   // between rows; the gap between items on a row is the labels' right padding
        Repeater {
            model: root.rows
            delegate: Controls.Label {
                required property var modelData
                rightPadding: Kirigami.Units.gridUnit - Kirigami.Units.smallSpacing
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
                text: modelData.label === "Length" || modelData.label === "Type" || modelData.label === "Format" || modelData.label === "Version" || modelData.label === "Released"
                      ? modelData.value : modelData.label + " " + modelData.value
            }
        }
    }
    GridLayout {
        visible: !root.folded
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.smallSpacing
        Repeater {
            model: root.rows
            delegate: Controls.Label {
                required property var modelData
                required property int index
                Layout.row: index
                Layout.column: 0
                Layout.alignment: Qt.AlignTop
                text: modelData.label
                color: Kirigami.Theme.disabledTextColor
            }
        }
        Repeater {
            model: root.rows
            delegate: RowLayout {
                required property var modelData
                required property int index
                Layout.row: index
                Layout.column: 1
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                ServiceMark {
                    visible: !!modelData.format && root.a.source === "tidal"
                    size: Kirigami.Units.gridUnit * 0.9
                }
                Controls.Label {
                    visible: !!modelData.format && !!fmt.sourceText(root.a.source) && root.a.source !== "tidal"
                    text: fmt.sourceText(root.a.source)
                    font.weight: Font.DemiBold
                }
                ExplicitTag { visible: !!modelData.format && !!root.a.explicit }
                Controls.Label {
                    Layout.fillWidth: true
                    text: modelData.value
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    // Rating (Local albums that are not shows): the stars open Roon's rating menu; the Pick badge follows.
    RowLayout {
        visible: root.hasRating && !root.folded
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Rating"; color: Kirigami.Theme.disabledTextColor }
        Controls.ToolButton {
            id: stars
            flat: true
            contentItem: StarRating {
                readOnly: true
                value: Math.max(0, Number(root.a.profileRating) > 0 ? Number(root.a.profileRating) : Number(root.a.rating) || 0)
            }
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Rating"
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.openRating(stars)
        }
        Kirigami.Icon {
            visible: !!root.a.isPick
            source: "starred-symbolic"
            color: Kirigami.Theme.neutralTextColor
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            Controls.ToolTip.visible: ClientOptions.tooltips && pickHover.hovered
            Controls.ToolTip.text: "Pick"
            HoverHandler { id: pickHover }
        }
    }

    // "Unidentified" opens the album editor for this album; "Duplicate" is plain.
    RowLayout {
        visible: root.a.identified === false || !!root.a.isDuplicate
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            visible: root.a.identified === false
            text: "Unidentified"
            color: Kirigami.Theme.negativeTextColor
            font.underline: unidHover.hovered
            HoverHandler { id: unidHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.openUnidentified() }
            Accessible.role: Accessible.Link
        }
        Controls.Label {
            visible: !!root.a.isDuplicate
            text: "Duplicate"
            color: Kirigami.Theme.disabledTextColor
        }
    }

    // "Images": N Image(s) and N PDF(s) links, only when the album is available.
    RowLayout {
        visible: root.hasImages
        spacing: Kirigami.Units.largeSpacing
        Controls.Label { text: "Images"; color: Kirigami.Theme.disabledTextColor; visible: !root.folded }
        Controls.Label {
            visible: root.imageCount > 0
            text: root.imageCount + (root.imageCount === 1 ? " Image" : " Images")
            color: Kirigami.Theme.linkColor
            font.underline: imgHover.hovered
            HoverHandler { id: imgHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.openGallery() }
            Accessible.role: Accessible.Link
        }
        Controls.Label {
            visible: root.docs.length > 0
            text: root.docs.length + (root.docs.length === 1 ? " PDF" : " PDFs")
            color: Kirigami.Theme.linkColor
            font.underline: pdfHover.hovered
            HoverHandler { id: pdfHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.openDocuments() }
            Accessible.role: Accessible.Link
        }
    }
}
