import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import QtCore
import LoomKirigami
import "EditUtil.js" as U

// One field of Roon's single editors (the layered field of edit.broo): its current value, where the value comes from
// (Roon / your file / your edit), the choices "Prefer Roon data" / "Prefer file data" / "Edit" (only the layers the unit has),
// and a checkmark that takes an edit back. Lists are chips (genres, labels, primary artist links, composers) or the credits summary.
// The state lives in `session` (EditSession): this only shows it and asks it to change.
ColumnLayout {
    id: root
    property var session
    property string fieldKey
    // The host opens the dialogs these ask for.
    signal editCredits()
    signal addPerformer()
    signal pickImage()

    readonly property var u: session ? session.unit(fieldKey) : ({})
    readonly property string kind: u.kind || "string"
    readonly property bool isList: kind === "strings" || kind === "performers" || kind === "credits"
    readonly property string pref: session ? session.pref(fieldKey) : "edit"
    readonly property var shown: session ? session.value(fieldKey) : null
    readonly property string err: session ? session.unitError(fieldKey) : ""
    readonly property bool isImage: kind === "image"
    readonly property bool labelsLike: kind === "strings" && !!u.hasFile && !!u.hasMeta && u.preference !== undefined && fieldKey === "labels"

    // Roon's wording: the artwork choices are short, the others say "data".
    readonly property var choices: {
        const out = [];
        if (isList && !labelsLike || kind === "grouping" || kind === "credits")
            return out;
        const brief = isImage;
        if (u.hasMeta) out.push({ text: brief ? "Prefer Roon" : "Prefer Roon data", pref: "meta" });
        if (u.hasFile) out.push({ text: brief ? "Prefer file" : "Prefer file data", pref: "file" });
        if (u.canBase) out.push({ text: "Prefer best", pref: "base" });
        if (u.hasEdit && !labelsLike) out.push({ text: "Edit", pref: "edit" });
        return out;
    }
    readonly property int choiceIndex: {
        const p = labelsLike ? session.listPref(fieldKey) : pref;
        for (let i = 0; i < choices.length; ++i)
            if (choices[i].pref === p)
                return i;
        return -1;
    }
    // Roon's captions when the chosen layer is empty and the other one fills in.
    readonly property string caption: {
        if (isList || isImage || kind === "bool" || kind === "grouping" || pref === "edit")
            return "";
        const fileV = u.file, metaV = u.meta;
        if (pref === "meta" && U.blank(metaV) && !U.blank(fileV) && u.hasFile)
            return "Data from your file is being used because Roon does not have this data.";
        if (pref === "file" && U.blank(fileV) && !U.blank(metaV) && u.hasMeta)
            return "Roon data is being used because your file does not have this data.";
        return "";
    }
    readonly property string sourceIcon: {
        const p = labelsLike ? session.listPref(fieldKey) : pref;
        return p === "edit" ? "document-edit" : p === "file" ? "audio-x-generic" : p === "base" ? "starred-symbolic" : "internet-services";
    }
    readonly property string sourceTip: {
        const p = labelsLike ? session.listPref(fieldKey) : pref;
        return p === "edit" ? "Your edit" : p === "file" ? "Your file" : p === "base" ? "Prefer best" : "Roon";
    }
    // A bool's two words.
    readonly property string yes: fieldKey === "displayDiscMetadata" ? "Display" : "Yes"
    readonly property string no: fieldKey === "displayDiscMetadata" ? "Hide" : "No"
    readonly property string placeKind: fieldKey === "birthPlace" || fieldKey === "deathPlace" ? "places"
                                      : fieldKey === "country" ? "countries" : ""

    function text(v) {
        if (U.blank(v))
            return "";
        if (kind === "bool")
            return v ? yes : no;
        if (kind === "datetime")
            return String(v).replace("T", " ");
        if (kind === "grouping")
            return U.groupingText(v);
        return String(v);
    }
    function imageObj() {
        const e = session.edits[fieldKey];
        if (pref === "edit") {
            if (e && e.upload)
                return { path: e.upload.path || "" };
            if (e && e.value)
                return e.value;
            return u.edit || u.value || null;
        }
        const first = pref === "file" ? u.file : pref === "meta" ? u.meta : u.base;
        return first || u.value || u.base || u.meta || u.file || null;
    }

    spacing: Kirigami.Units.smallSpacing

    // ---------------------------------------------------------------- header: label, source, choices, checkmark
    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            text: root.u.label || root.fieldKey
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Kirigami.Icon {
            visible: root.choices.length > 0
            Layout.preferredWidth: Kirigami.Units.iconSizes.small
            Layout.preferredHeight: Kirigami.Units.iconSizes.small
            source: root.sourceIcon
            color: Kirigami.Theme.disabledTextColor
            Controls.ToolTip.text: root.sourceTip
            Controls.ToolTip.visible: ClientOptions.tooltips && srcHover.hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            HoverHandler { id: srcHover }
        }
        Controls.ComboBox {
            id: prefBox
            visible: root.choices.length > 1
            Layout.preferredWidth: Kirigami.Units.gridUnit * 9.5
            model: root.choices
            textRole: "text"
            currentIndex: root.choiceIndex
            onActivated: idx => {
                const c = root.choices[idx];
                if (root.labelsLike)
                    root.session.setLabelsPref(root.fieldKey, c.pref);
                else
                    root.session.setUnit(root.fieldKey, c.pref);
            }
        }
        Controls.ToolButton {
            visible: !root.isList && root.session && root.session.canRevert(root.fieldKey)
            icon.name: "dialog-ok-apply"
            display: Controls.AbstractButton.IconOnly
            text: "Revert"
            Controls.ToolTip.text: "Revert"
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.session.revertUnit(root.fieldKey)
        }
    }

    // ---------------------------------------------------------------- the value
    Loader {
        Layout.fillWidth: true
        sourceComponent: {
            switch (root.kind) {
            case "string": return root.pref === "edit" ? (root.placeKind !== "" ? cPlace : cString) : cRead;
            case "int": return root.pref === "edit" ? cInt : cRead;
            case "date": return root.pref === "edit" ? cDate : cRead;
            case "datetime": return root.pref === "edit" ? cDateTime : cRead;
            case "bool": return root.pref === "edit" ? cBool : cRead;
            case "enum": return root.pref === "edit" ? cEnum : cRead;
            case "image": return cImage;
            case "grouping": return cGrouping;
            case "strings": return cStrings;
            case "performers": return cPerformers;
            case "credits": return cCredits;
            }
            return cRead;
        }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.caption !== ""
        text: root.caption
        wrapMode: Text.Wrap
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.err !== ""
        text: root.err === "can't be empty" ? (root.u.label || "") + " can't be empty." : root.err === "number" ? "Please enter a number." : root.err === "image" ? "Add an image first." : "Roon needs a " + root.err + " here."
        wrapMode: Text.Wrap
        font: Ui.smallFont
        color: Kirigami.Theme.negativeTextColor
    }

    // ---------------------------------------------------------------- the editors
    Component {
        id: cRead
        Controls.Label {
            readonly property string t: root.text(root.shown)
            text: t === "" ? "No value set" : t
            color: t === "" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
            wrapMode: Text.Wrap
        }
    }
    Component {
        id: cString
        Controls.TextField {
            text: U.blank(root.shown) ? "" : String(root.shown)
            placeholderText: "No value set"
            onTextEdited: root.session.setUnit(root.fieldKey, "edit", text)
        }
    }
    Component {
        id: cPlace
        TypeaheadField {
            kind: root.placeKind
            autoText: root.session.typeAhead[root.fieldKey] || ""
            text: U.blank(root.shown) ? "" : String(root.shown)
            placeholderText: "No value set"
            onTextEdited: root.session.setUnit(root.fieldKey, "edit", text)
        }
    }
    Component {
        id: cInt
        Controls.TextField {
            text: U.blank(root.shown) ? "" : String(root.shown)
            placeholderText: "No value set"
            inputMethodHints: Qt.ImhDigitsOnly
            validator: RegularExpressionValidator { regularExpression: /^\d{0,9}$/ }
            onTextEdited: root.session.setUnit(root.fieldKey, "edit", text === "" ? null : Number(text))
        }
    }
    Component {
        id: cDate
        DateBoxes {
            text: U.blank(root.shown) ? "" : String(root.shown)
            onEdited: value => root.session.setUnit(root.fieldKey, "edit", value)
        }
    }
    Component {
        id: cDateTime
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            DateBoxes {
                withTime: true
                text: U.blank(root.shown) ? "" : String(root.shown)
                onEdited: value => { root.session.importMode = ""; root.session.setUnit(root.fieldKey, "edit", value); }
            }
            // Roon's two links under the import date: the file's own times.
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Controls.Button {
                    flat: true
                    visible: !!(root.u.fileTimes && root.u.fileTimes.fromCreation)
                    text: "Set from file creation date"
                    checkable: true
                    checked: root.session.importMode === "creation"
                    onClicked: {
                        root.session.setUnit(root.fieldKey, "edit", root.u.fileTimes.fromCreation);
                        root.session.importMode = "creation";
                    }
                }
                Controls.Button {
                    flat: true
                    visible: !!(root.u.fileTimes && root.u.fileTimes.fromModification)
                    text: "Set from file modification date"
                    checkable: true
                    checked: root.session.importMode === "modification"
                    onClicked: {
                        root.session.setUnit(root.fieldKey, "edit", root.u.fileTimes.fromModification);
                        root.session.importMode = "modification";
                    }
                }
            }
        }
    }
    Component {
        id: cBool
        Controls.Switch {
            text: checked ? root.yes : root.no
            checked: !!root.shown
            onToggled: root.session.setUnit(root.fieldKey, "edit", checked)
        }
    }
    Component {
        id: cEnum
        Controls.ComboBox {
            model: root.u.choices || []
            currentIndex: Math.max(0, (root.u.choices || []).indexOf(root.shown))
            onActivated: idx => root.session.setUnit(root.fieldKey, "edit", (root.u.choices || [])[idx])
        }
    }
    Component {
        id: cImage
        RowLayout {
            id: imgRow
            spacing: Kirigami.Units.largeSpacing
            readonly property var obj: root.imageObj()
            Item {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                Layout.preferredHeight: Kirigami.Units.gridUnit * 6
                CoverImage {
                    anchors.fill: parent
                    visible: !!imgRow.obj && !imgRow.obj.path
                    imageKey: imgRow.obj && imgRow.obj.key ? String(imgRow.obj.key) : ""
                    round: root.fieldKey === "mainImage" && root.session.kind !== "album"
                    fallbackIcon: root.fieldKey === "mainImage" && root.session.kind !== "album" ? "user" : "media-optical-audio"
                }
                Image {
                    anchors.fill: parent
                    visible: !!imgRow.obj && !!imgRow.obj.path
                    source: imgRow.obj && imgRow.obj.path ? "file://" + imgRow.obj.path : ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                // `edit_albums.main_image`: a click on the preview opens `bigger_image_dialog`.
                TapHandler {
                    enabled: !!imgRow.obj
                    onTapped: bigImage.show(imgRow.obj && imgRow.obj.key ? imgRow.obj.key : "", imgRow.obj && imgRow.obj.path ? imgRow.obj.path : "")
                }
                HoverHandler { enabled: !!imgRow.obj; cursorShape: Qt.PointingHandCursor }
                BigImageDialog { id: bigImage }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    readonly property var o: imgRow.obj
                    text: !o ? "No image" : o.path ? o.path.split("/").pop()
                        : (o.width && o.height ? o.width + " x " + o.height + (o.format ? " " + o.format : "") : "Image")
                    color: !imgRow.obj ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
                    elide: Text.ElideMiddle
                }
                Controls.Button {
                    visible: root.pref === "edit"
                    icon.name: "insert-image"
                    text: imgRow.obj ? "Change image" : "Add image"
                    onClicked: root.pickImage()
                }
            }
        }
    }
    Component {
        id: cGrouping
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: U.groupingText(root.u.value) === "" ? "No value set" : U.groupingText(root.u.value); wrapMode: Text.Wrap }
            Controls.Switch {
                Layout.fillWidth: true
                text: "Disable multi-part compositions on this album"
                checked: root.pref === "edit"
                onToggled: {
                    if (checked) root.session.setUnit(root.fieldKey, "edit");
                    else root.session.revertUnit(root.fieldKey);
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: root.pref !== "edit"
                text: "Since neither your files nor Roon provide composition/part information, Roon is attempting to re-construct this information using track titles."
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
    Component {
        id: cStrings
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            readonly property var fileLayer: root.u.file || []
            readonly property var metaLayer: root.u.meta || []
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.session.listValues(root.fieldKey)
                    delegate: Kirigami.Chip {
                        required property string modelData
                        text: modelData
                        // The three layers: your edit (added here), your file, Roon.
                        icon.name: U.indexOfElement("strings", root.u.base || [], modelData) >= 0 ? (fileLayerHas(modelData) ? "audio-x-generic" : "internet-services") : "document-edit"
                        function fileLayerHas(n) { return U.indexOfElement("strings", root.u.file || [], n) >= 0 && U.indexOfElement("strings", root.u.meta || [], n) < 0; }
                        checkable: false
                        onRemoved: root.session.listRemove(root.fieldKey, modelData)
                    }
                }
                Controls.Label {
                    visible: root.session.listValues(root.fieldKey).length === 0
                    text: "No value set"
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TypeaheadField {
                    id: entry
                    Layout.fillWidth: true
                    kind: root.fieldKey === "labels" ? "labels" : "genres"
                    language: localizedSwitch.visible && localizedSwitch.checked ? Qt.locale().name.split("_")[0] : ""
                    autoText: root.session.typeAhead[root.fieldKey] || ""
                    placeholderText: root.fieldKey === "labels" ? "Additional labels?" : "Search for genre"
                    onAccepted: add.clicked()
                    onPicked: name => { root.session.listAdd(root.fieldKey, name); entry.text = ""; }
                }
                Controls.Button {
                    id: add
                    icon.name: "list-add"
                    text: "Add"
                    enabled: entry.text.trim() !== ""
                    onClicked: { root.session.listAdd(root.fieldKey, entry.text.trim()); entry.text = ""; }
                }
            }
            // text_filter_language: with the Library's localized names on, the genre suggestions match the genres' names in
            // the current language (libraryStatus.localizedNamesEnabled).
            Controls.Switch {
                id: localizedSwitch
                Layout.fillWidth: true
                visible: root.fieldKey === "genres" && !!(Roon.libraryStatus || ({})).localizedNamesEnabled
                text: "Localized genre names"
                checked: genreLang.localized
                onToggled: genreLang.localized = checked
                Settings { id: genreLang; category: "editor"; property bool localized: false }
            }
        }
    }
    Component {
        id: cPerformers
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: root.session.listValues(root.fieldKey)
                    delegate: Kirigami.Chip {
                        required property var modelData
                        text: modelData.name
                        checkable: false
                        icon.name: "user"
                        onRemoved: root.session.listRemove(root.fieldKey, modelData)
                    }
                }
                Controls.Label {
                    visible: root.session.listValues(root.fieldKey).length === 0
                    text: "No value set"
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Controls.Button {
                icon.name: "list-add"
                text: root.fieldKey === "composers" ? "Add composer" : "Add primary artist"
                onClicked: root.addPerformer()
            }
        }
    }
    Component {
        id: cCredits
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: U.creditsSummary(root.u.values || [], root.session.listValues(root.fieldKey))
                wrapMode: Text.Wrap
            }
            Controls.Button {
                icon.name: "edit-entry"
                text: "Edit credits"
                onClicked: root.editCredits()
            }
        }
    }
}
