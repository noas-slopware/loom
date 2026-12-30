import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's layered edit field (ED-074): the value in use with where it comes from ("Roon", "File", "Edit", "Best";
// "No value set" without one), the layers that exist as choices ("Prefer Roon data", "Prefer file data", "Prefer best",
// "Edit"), the input for the unit's kind, Roon's captions when a layer is empty, and a reset that drops the draft.
// `unit` is editInfo's unit; `entry` the draft ({pref, value} / {pref, upload}) or undefined; changed(entry) reports it.
Rectangle {
    id: root
    property var unit: ({})
    property var entry
    property var images: []
    property bool importDate: false
    signal changed(var entry)
    signal setFromFile(string which)     // import date: "creation" | "modification"
    signal addImage
    readonly property string pref: entry !== undefined ? entry.pref : (unit.preference || "meta")
    readonly property var current: entry !== undefined ? (entry.pref === "edit" ? entry.value : layerValue(entry.pref)) : unit.value
    readonly property bool edited: entry !== undefined
    // A bool's two words.
    property string yes: "Yes"
    property string no: "No"
    function layerValue(p) { return p === "meta" ? unit.meta : p === "file" ? unit.file : p === "base" ? unit.base : unit.edit; }
    function has(v) { return v !== null && v !== undefined && v !== ""; }
    function show(v) {
        if (!has(v)) return "No value set";
        switch (unit.kind) {
        case "bool": return v ? yes : no;
        case "image": return v.width ? v.width + " x " + v.height + (v.format ? " " + v.format : "") : (v.upload ? "New image" : "Image");
        case "grouping": return (v.trackCount === 1 ? "1 track" : (v.trackCount || 0) + " tracks") + ", " + (v.performanceCount === 1 ? "1 performance" : (v.performanceCount || 0) + " performances");
        case "datetime": return String(v).replace("T", " ");
        default: return String(v);
        }
    }
    readonly property var choices: {
        const c = [];
        if (unit.hasMeta) c.push({ text: "Prefer Roon data", value: "meta" });
        if (unit.hasFile) c.push({ text: "Prefer file data", value: "file" });
        if (unit.canBase) c.push({ text: "Prefer best", value: "base" });
        if (unit.hasEdit !== false && unit.kind !== "grouping") c.push({ text: "Edit", value: "edit" });
        return c;
    }
    readonly property string caption: pref === "meta" && !has(unit.meta) && has(unit.file) ? "Data from your file is being used because Roon does not have this data."
                                    : pref === "file" && !has(unit.file) && has(unit.meta) ? "Roon data is being used because your file does not have this data." : ""
    function choose(p) {
        if (p === "edit") changed({ pref: "edit", value: has(current) ? current : (unit.kind === "bool" ? false : "") });
        else if (p === (unit.preference || "meta") && !edited) return;
        else changed({ pref: p });
    }
    // Dates and times as Roon's helper does: separate parts.
    function parts(v, n) { const m = String(v || "").match(/\d+/g) || []; const out = []; for (let i = 0; i < n; i++) out.push(m[i] || ""); return out; }
    function pad(s, n) { s = String(s); while (s.length < n) s = "0" + s; return s; }
    function joinDate(p) { if (!p[0]) return ""; let s = p[0]; if (p[1]) { s += "-" + pad(p[1], 2); if (p[2]) s += "-" + pad(p[2], 2); } return s; }
    function joinTime(p) { return p[0] ? p[0] + "-" + pad(p[1] || 1, 2) + "-" + pad(p[2] || 1, 2) + "T" + pad(p[3] || 0, 2) + ":" + pad(p[4] || 0, 2) + ":" + pad(p[5] || 0, 2) : ""; }

    implicitHeight: col.implicitHeight + Style.spacingM * 2
    radius: Style.cornerRadiusM
    color: Style.hostChipSurface
    Column {
        id: col
        x: Style.spacingL
        y: Style.spacingM
        width: parent.width - Style.spacingL * 2
        spacing: Style.spacingXS
        Item {
            width: parent.width
            height: Math.max(head.implicitHeight, 32)
            Column {
                id: head
                anchors.left: parent.left
                anchors.right: resetBtn.left
                anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: root.unit.label || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                Row {
                    width: parent.width
                    spacing: Style.spacingS
                    Rectangle {
                        height: 20; width: srcText.implicitWidth + Style.spacingS * 2; radius: 10
                        anchors.verticalCenter: parent.verticalCenter
                        color: root.pref === "edit" ? Style.tertiaryContainer : Style.secondaryContainer
                        visible: root.has(root.current)
                        LineText { id: srcText; anchors.centerIn: parent; font.pixelSize: Style.fontSizeSmall
                            text: ({ meta: "Roon", file: "File", edit: "Edit", base: "Best" })[root.pref] || ""
                            color: root.pref === "edit" ? Style.onTertiaryContainer : Style.onSecondaryContainer }
                    }
                    LineText { width: parent.width - 80; text: root.show(root.current); font.pixelSize: Style.fontSizeLarge; color: root.has(root.current) ? Style.onSurface : Style.onSurfaceVariant }
                }
            }
            LoomIconButton { id: resetBtn; visible: root.edited; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; iconName: "check"; tooltipText: "Revert"; buttonSize: 32; onClicked: root.changed(undefined) }
        }
        LineText { visible: root.caption !== ""; width: parent.width; text: root.caption; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        ConnectedButtonGroup {
            visible: root.choices.length > 1 && !Ui.compact
            buttonHeight: Style.buttonHeightXS
            value: root.pref
            options: root.choices
            onSelected: v => root.choose(v)
        }
        // Compact windows: the same choices as a wrapping row of buttons.
        Flow {
            visible: root.choices.length > 1 && Ui.compact
            width: parent.width
            spacing: Style.spacingXS
            Repeater { model: root.choices; delegate: LoomButton { required property var modelData; variant: root.pref === modelData.value ? "tonal" : "text"; text: modelData.text; buttonHeight: Style.buttonHeightXS; onClicked: root.choose(modelData.value) } }
        }
        // The input for "Edit", by kind.
        Loader {
            width: parent.width
            active: root.pref === "edit" || root.unit.kind === "grouping"
            visible: active
            sourceComponent: ({ string: strComp, int: strComp, date: dateComp, datetime: timeComp, bool: boolComp, enum: enumComp, image: imgComp, grouping: groupComp })[root.unit.kind] || strComp
        }
    }
    Component {
        id: strComp
        LoomTextField {
            text: root.has(root.current) ? String(root.current) : ""
            inputMethodHints: root.unit.kind === "int" ? Qt.ImhDigitsOnly : Qt.ImhNone
            isError: !!root.unit.required && text.trim() === ""
            onEdited: root.changed({ pref: "edit", value: root.unit.kind === "int" ? (text.trim() === "" ? null : parseInt(text)) : text })
        }
    }
    Component {
        id: dateComp
        Row {
            id: dr
            spacing: Style.spacingS
            readonly property var p: root.parts(root.current, 3)
            Repeater {
                model: [{ c: "Year", w: 84, ph: "YYYY" }, { c: "Month", w: 64, ph: "MM" }, { c: "Day", w: 64, ph: "DD" }]
                delegate: Column {
                    required property var modelData
                    required property int index
                    LoomTextField {
                        width: modelData.w; placeholderText: modelData.ph; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly
                        text: dr.p[index]
                        onEdited: { const q = dr.p.slice(); q[index] = text.trim(); root.changed({ pref: "edit", value: root.joinDate(q) }); }
                    }
                    LineText { text: modelData.c; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                }
            }
        }
    }
    Component {
        id: timeComp
        Column {
            id: tr
            spacing: Style.spacingXS
            readonly property var p: root.parts(root.current, 6)
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: [{ c: "Year", w: 76 }, { c: "Month", w: 56 }, { c: "Day", w: 56 }, { c: "Hour", w: 56 }, { c: "Minute", w: 56 }, { c: "Second", w: 56 }]
                    delegate: Column {
                        required property var modelData
                        required property int index
                        LoomTextField {
                            width: modelData.w; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly
                            text: tr.p[index]
                            onEdited: { const q = tr.p.slice(); q[index] = text.trim(); root.changed({ pref: "edit", value: root.joinTime(q) }); }
                        }
                        LineText { text: modelData.c; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    }
                }
            }
            Row {
                visible: root.importDate
                spacing: Style.spacingM
                LinkText { visible: !root.unit.fileTimes || root.unit.fileTimes.fromCreation !== false; text: "Set from file creation date"; color: Style.primary; onActivated: root.setFromFile("creation") }
                LinkText { visible: !root.unit.fileTimes || root.unit.fileTimes.fromModification !== false; text: "Set from file modification date"; color: Style.primary; onActivated: root.setFromFile("modification") }
            }
        }
    }
    Component {
        id: boolComp
        ConnectedButtonGroup {
            buttonHeight: Style.buttonHeightXS
            value: !!root.current
            options: [{ text: root.yes, value: true }, { text: root.no, value: false }]
            onSelected: v => root.changed({ pref: "edit", value: v })
        }
    }
    Component {
        id: enumComp
        ChoiceField {
            fieldWidth: 220
            options: (root.unit.choices || []).map(c => ({ value: c, label: c }))
            value: root.current
            onChoose: v => root.changed({ pref: "edit", value: v })
        }
    }
    Component {
        id: imgComp
        Row {
            spacing: Style.spacingM
            Repeater {
                model: root.images || []
                delegate: Rectangle {
                    required property var modelData
                    width: 72; height: 72; radius: Style.cornerRadiusS
                    color: "transparent"
                    border.width: root.current && root.current.oid === modelData.oid ? 3 : 0
                    border.color: Style.primary
                    CoverArt { anchors.fill: parent; anchors.margins: 3; imageKey: modelData.key || ""; requestSize: 144 }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.changed({ pref: "edit", value: { oid: modelData.oid } }); onDoubleClicked: if (modelData.key) Ui.bigImage(modelData.key) }
                }
            }
            LoomButton { anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; iconName: "add_photo_alternate"; text: root.has(root.current) ? "Change image" : "Add image"; buttonHeight: Style.buttonHeightXS; onClicked: root.addImage() }
        }
    }
    Component {
        id: groupComp
        Column {
            width: parent ? parent.width : 0
            spacing: Style.spacingXS
            LineText { width: parent.width; text: "Since neither your files nor Roon provide composition/part information, Roon is attempting to re-construct this information using track titles."; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone; visible: !root.unit.hasFile && !root.unit.hasMeta }
            DCheck { width: parent.width; text: "Disable multi-part compositions on this album"; checked: root.pref === "edit"; onToggled: on => root.changed(on ? { pref: "edit" } : undefined) }
        }
    }
}
