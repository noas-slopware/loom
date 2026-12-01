import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// Roon's disc list (dialog_edit_discs, "Discs") of a box set: the album and artist, a status line, "Filter", and one row per disc
// (cover, title or "Disc N", year, length, linked album, an edit pencil that opens the disc editor). Changes are kept with the
// album editor's session (session.discEdits) and written by its Save. "Done".
SheetDialog {
    id: root
    property var session: null
    property string footerNote: ""
    readonly property var info: session ? session.info : ({})
    readonly property var discs: info.discs || []
    readonly property var pending: session ? session.discEdits : ({})
    readonly property string needle: filter.text.trim().toLowerCase()

    function titleOf(d) {
        const e = pending[d.mediaNumber];
        const t = e && e.title ? (e.title.pref === "edit" ? e.title.value : (e.title.pref === "file" ? d.title.file : d.title.meta)) : d.title.value;
        return !U.blank(t) ? String(t) : "Disc " + d.mediaNumber;
    }
    function yearOf(d) {
        const e = pending[d.mediaNumber];
        const y = e && e.releaseDate ? (e.releaseDate.pref === "edit" ? e.releaseDate.value : (e.releaseDate.pref === "file" ? d.releaseDate.file : d.releaseDate.meta)) : d.releaseDate.value;
        return U.blank(y) ? "—" : String(y).substring(0, 4);
    }
    function isIdentified(d) {
        const e = pending[d.mediaNumber];
        if (e && e.link)
            return e.link === "identify";
        return !!d.identified;
    }
    function linkedText(d) {
        const e = pending[d.mediaNumber];
        const t = e && e.link === "identify" ? (e.memberTitle || "") : (isIdentified(d) ? (d.memberAlbumTitle || "") : "");
        return isIdentified(d) ? (t !== "" ? t : "An album in Roon") : "Not identified";
    }
    readonly property bool anyIdentified: discs.some(d => isIdentified(d))
    readonly property bool hasDetails: discs.some(d => !U.blank(d.title.value) || !U.blank(d.releaseDate.value) || d.identified)
    readonly property var shown: discs.filter(d => needle === "" || (titleOf(d) + " " + linkedText(d)).toLowerCase().indexOf(needle) >= 0)
    readonly property int identifiedCount: discs.filter(d => isIdentified(d)).length

    function openFor(s) {
        session = s;
        filter.text = "";
        footerNote = "";
        open();
    }
    function edit(d) { editor.openFor(d, discs.length, pending[d.mediaNumber]); }
    // Screenshot hooks: the first disc's editor, and its Identify disc dialog.
    function shotEditor() { if (discs.length > 0) edit(discs[0]); }
    function shotIdentify() { shotEditor(); editor.shotIdentify(); }
    function shotIdentifySearch() { shotEditor(); editor.shotIdentify(true); }

    title: "Discs"
    preferredWidth: Kirigami.Units.gridUnit * 38
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok-apply"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            text: (root.info.header ? (root.info.header.title || "") : "") + (root.info.header && root.info.header.performedBy ? " · " + root.info.header.performedBy : "")
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.info.discStatus || ""
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !root.hasDetails
            wrapMode: Text.Wrap
            text: "Roon has no per-disc details for this set yet. Open a disc to add a title, year or artwork, or to identify it."
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.TextField { id: filter; Layout.fillWidth: true; placeholderText: "Filter" }
        // Column heads (desktop): "#", "Disc title", "Tracks", "Year" / "Length", "Linked album".
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            visible: !root.sheet && root.shown.length > 0
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 5.5; text: "#"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.fillWidth: true; text: "Disc title"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5; text: "Tracks"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 4.5; text: root.anyIdentified ? "Year" : "Length"; color: Kirigami.Theme.disabledTextColor }
            Controls.Label { Layout.preferredWidth: Kirigami.Units.gridUnit * 9; visible: root.anyIdentified; text: "Linked album"; color: Kirigami.Theme.disabledTextColor }
            Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 2 }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: root.shown.length === 0
            text: "No discs match \"" + filter.text.trim() + "\""
            color: Kirigami.Theme.disabledTextColor
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 20, contentHeight)
            visible: root.shown.length > 0
            clip: true
            model: root.shown
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                implicitHeight: Kirigami.Units.gridUnit * 3.4
                onClicked: root.edit(row.modelData)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    RowLayout {
                        Layout.preferredWidth: root.sheet ? -1 : Kirigami.Units.gridUnit * 5.5
                        spacing: Kirigami.Units.smallSpacing
                        CoverImage {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.4
                            imageKey: row.modelData.image ? String(row.modelData.image.key || "") : ""
                            requestSize: 96
                        }
                        Controls.Label { visible: !root.sheet; text: row.modelData.mediaNumber; color: Kirigami.Theme.disabledTextColor }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: root.titleOf(row.modelData); elide: Text.ElideRight }
                        // The narrow layout puts the rest under the title.
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: root.sheet
                            text: row.modelData.trackCount + " tracks · " + (root.anyIdentified ? root.yearOf(row.modelData) : Ui.lengthText(row.modelData.lengthSeconds)) + " · " + root.linkedText(row.modelData)
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    Controls.Label { visible: !root.sheet; Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5; text: row.modelData.trackCount }
                    Controls.Label {
                        visible: !root.sheet
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 4.5
                        text: root.anyIdentified ? root.yearOf(row.modelData) : Ui.lengthText(row.modelData.lengthSeconds)
                    }
                    Controls.Label {
                        visible: !root.sheet && root.anyIdentified
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 9
                        text: root.linkedText(row.modelData)
                        elide: Text.ElideRight
                    }
                    Controls.ToolButton {
                        icon.name: "document-edit"
                        display: Controls.AbstractButton.IconOnly
                        text: "Edit disc"
                        onClicked: root.edit(row.modelData)
                    }
                }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.footerNote !== "" ? root.footerNote : root.identifiedCount + " of " + root.discs.length + " discs"
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
    }

    DiscEditorDialog {
        id: editor
        onSaved: (n, patch) => {
            if (Object.keys(patch).length === 0)
                root.session.dropDisc(n);
            else
                root.session.setDisc(n, patch);
            const d = root.discs.find(x => x.mediaNumber === n);
            root.footerNote = patch.link === "identify" ? "Disc " + n + " identified as " + (patch.memberTitle || "an album in Roon")
                : patch.link === "deny" ? "Disc " + n + " left as it is" : "";
        }
    }
}
