import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// Roon's disc editor (dialog_edit_disc), "Disc N": identified as <album> or "Not identified" with a way to match the disc, then
// "Or edit manually": Disc title, Release date, Disc artwork, as layered fields. "Revert edits..." takes Title, Year, Artwork back.
// Save keeps the change with the album editor (editSave discs {mediaNumber, title?, releaseDate?, artwork?, link?, memberAlbumId?}),
// which writes it when the album is saved. saved(mediaNumber, patch) tells the list.
SheetDialog {
    id: root
    property var disc: ({})                   // one entry of editInfo.discs
    property var total: 1
    property var link: ({})                   // the choice made here: {link, memberAlbumId, title}
    property bool revertTitle: false
    property bool askRevert: false
    property var revertPick: ({})
    signal saved(int mediaNumber, var patch)
    readonly property int number: disc.mediaNumber || 1
    readonly property bool identified: link.link === "identify" || (link.link !== "deny" && link.link !== "revert" && !!disc.identified)
    readonly property string linkedTitle: link.link === "identify" ? (link.title || "") : (link.link === "deny" || link.link === "revert" ? "" : (disc.memberAlbumTitle || ""))
    readonly property bool changed: ds.dirty || !!link.link

    EditSession {
        id: ds
        kind: "disc"
        info: ({ order: ["title", "releaseDate", "artwork"], title: root.disc.title || ({}), releaseDate: root.disc.releaseDate || ({}), artwork: root.disc.artwork || ({}) })
    }

    // pending: what the album editor already holds for this disc.
    function openFor(d, count, pending) {
        disc = d;
        total = count;
        link = pending && pending.link ? { link: pending.link, memberAlbumId: pending.memberAlbumId, title: pending.memberTitle || "" } : ({});
        ds.reset();
        if (pending) {
            for (const k of ["title", "releaseDate", "artwork"]) {
                const e = pending[k];
                if (!e)
                    continue;
                if (e.upload) ds.uploadImage(k, e.upload);
                else ds.setUnit(k, e.pref, e.value);
            }
        }
        open();
    }
    function shotIdentify(search) { identify.openFor(number); if (search) identifySearch.start(); }
    Timer { id: identifySearch; interval: 500; onTriggered: identify.shotSearch() }
    function patch() {
        const out = {};
        for (const k of Object.keys(ds.edits))
            out[k] = ds.toSend(k);
        if (link.link) {
            out.link = link.link;
            if (link.memberAlbumId) out.memberAlbumId = link.memberAlbumId;
            if (link.title) out.memberTitle = link.title;
        }
        return out;
    }
    function save() {
        close();
        saved(number, patch());
    }
    // "Revert edits..." for the disc: Title (and the link with it), Year, Artwork.
    function doRevert() {
        const p = revertPick;
        if (p.title) {
            ds.revertUnit("title");
            if (identified)
                link = { link: "revert" };
        }
        if (p.releaseDate) ds.revertUnit("releaseDate");
        if (p.artwork) ds.revertUnit("artwork");
        revertPick = ({});
    }

    title: "Disc " + number
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Revert edits..."; icon.name: "edit-undo"; onTriggered: { root.revertPick = ({}); root.askRevert = true; } },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.changed && ds.valid; onTriggered: root.save() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                imageKey: root.disc.image ? String(root.disc.image.key || "") : ""
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    visible: root.identified
                    wrapMode: Text.Wrap
                    text: "Identified as " + (root.linkedTitle !== "" ? root.linkedTitle : "An album in Roon")
                    font.weight: Font.DemiBold
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !root.identified
                    text: "Not identified"
                    font.weight: Font.DemiBold
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !root.identified
                    wrapMode: Text.Wrap
                    text: "Match this disc to an album to fill in title, year and artwork."
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Button {
                    icon.name: "edit-find"
                    text: root.identified ? "Identify again" : "Identify disc"
                    onClicked: identify.openFor(root.number)
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Controls.Label { text: "Or edit manually"; font.weight: Font.DemiBold; color: Kirigami.Theme.disabledTextColor }
        EditField { Layout.fillWidth: true; session: ds; fieldKey: "title" }
        EditField { Layout.fillWidth: true; session: ds; fieldKey: "releaseDate" }
        EditField { Layout.fillWidth: true; session: ds; fieldKey: "artwork"; onPickImage: image.openFor() }
    }

    IdentifyDiscDialog {
        id: identify
        onChosen: choice => root.link = choice
        onManualRequested: root.open()
    }
    ImageDialog {
        id: image
        onChosen: upload => ds.uploadImage("artwork", upload)
    }

    // Revert edits for the disc: Title, Year, Artwork (edit.broo); reverting the title also drops the link.
    SheetDialog {
        title: "Revert edits"
        visible: root.askRevert
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        onClosed: root.askRevert = false
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.askRevert = false },
            Kirigami.Action {
                text: "Revert"
                icon.name: "edit-undo"
                enabled: Object.keys(root.revertPick).length > 0
                onTriggered: { root.askRevert = false; root.doRevert(); }
            }
        ]
        ColumnLayout {
            spacing: 0
            Repeater {
                model: [{ key: "title", label: "Title" }, { key: "releaseDate", label: "Year" }, { key: "artwork", label: "Artwork" }]
                delegate: Controls.CheckBox {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    checked: !!root.revertPick[modelData.key]
                    onClicked: { const p = Object.assign({}, root.revertPick); if (checked) p[modelData.key] = true; else delete p[modelData.key]; root.revertPick = p; }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: !!root.revertPick.title && root.identified
                wrapMode: Text.Wrap
                text: "Reverting the title also removes the link to " + (root.linkedTitle !== "" ? root.linkedTitle : "An album in Roon") + ", and the year and artwork that came from it."
                font: Ui.smallFont
                color: Kirigami.Theme.negativeTextColor
            }
        }
    }
}
