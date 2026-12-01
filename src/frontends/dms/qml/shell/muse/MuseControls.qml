import QtQuick
import Loom

// The generic MUSE control renderer: every `controls` entry of a filter (switch, number with
// min/max/step/unit, choice, a 0..1 mix slider) as a labelled row with its help text. Edits go out as
// dspSet {oid, prop, value}; the value shown is the Core's (the prop), never a local copy.
// A control with `section` starts Roon's sub-title (`sectionHelp` its note; "Customize" is an expander
// that starts folded), `sensitive: false` greys a row out, `rangeHint` is the line under it, and a
// choice whose options carry `series` is Roon's grouped preset list (name, description, "More info").
Column {
    id: root
    property var controls: []
    property var skipProps: []
    property var openSections: ({})
    spacing: 2
    readonly property var shown: (controls || []).filter(c => skipProps.indexOf(c.prop) < 0)
    // Rows: {section} headers and {control} rows; a control under a folded expander is left out.
    readonly property var rows: {
        const out = [];
        let folded = false;
        for (const c of shown) {
            if (c.section) {
                const expander = c.section === "Customize";
                folded = expander && !openSections[c.section];
                out.push({ section: c.section, help: c.sectionHelp || "", expander: expander, open: !folded });
            }
            if (!folded)
                out.push({ control: c });
        }
        return out;
    }
    function toggleSection(name) {
        const m = Object.assign({}, openSections);
        m[name] = !m[name];
        openSections = m;
    }
    function isFirst(i) { return i === 0 || !!rows[i - 1].section; }
    function isLast(i) { return i === rows.length - 1 || !!rows[i + 1].section; }
    function grouped(c) { return c.type === "choice" && (c.options || []).some(o => !!o.series); }

    Repeater {
        model: root.rows
        delegate: Loader {
            id: slot
            required property var modelData
            required property int index
            width: root.width
            sourceComponent: modelData.section ? sectionComp : root.grouped(modelData.control) ? seriesComp : modelData.control.type === "number" && modelData.control.percent ? mixComp : controlComp

            Component {
                id: sectionComp
                Item {
                    width: slot.width
                    height: secCol.implicitHeight + Ui.spacingL + Ui.spacingXS
                    Column {
                        id: secCol
                        y: Ui.spacingL
                        width: parent.width - (exp.visible ? exp.width : 0)
                        leftPadding: Ui.spacingS
                        StyledText { width: parent.width - Ui.spacingS; text: slot.modelData.section; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                        StyledText {
                            visible: slot.modelData.help !== ""
                            width: parent.width - Ui.spacingS
                            text: slot.modelData.help
                            color: Theme.onSurfaceVariant
                            font.pixelSize: Ui.fontSizeSmall
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                        }
                    }
                    DIconButton {
                        id: exp
                        visible: slot.modelData.expander
                        anchors.right: parent.right
                        y: Ui.spacingS
                        icon: slot.modelData.open ? "expand_less" : "expand_more"
                        tooltip: slot.modelData.open ? "Collapse" : "Expand"
                        onClicked: root.toggleSection(slot.modelData.section)
                    }
                    MouseArea { visible: slot.modelData.expander; anchors.fill: secCol; cursorShape: Qt.PointingHandCursor; onClicked: root.toggleSection(slot.modelData.section) }
                }
            }

            // Roon's grouped list (Audeze presets): a header per series, a row per model with its description and "More info".
            Component {
                id: seriesComp
                Column {
                    id: sc
                    readonly property var c: slot.modelData.control
                    width: slot.width
                    spacing: 2
                    StyledText { width: parent.width; leftPadding: Ui.spacingS; text: sc.c.label || ""; font.pixelSize: Ui.fontSizeMedium; visible: text !== "" }
                    StyledText { width: parent.width; leftPadding: Ui.spacingS; bottomPadding: Ui.spacingS; text: sc.c.help || ""; visible: text !== ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    Repeater {
                        model: sc.c.options || []
                        delegate: Column {
                            id: opt
                            required property var modelData
                            required property int index
                            readonly property var prevOpt: index > 0 ? sc.c.options[index - 1] : null
                            readonly property bool head: !prevOpt || prevOpt.series !== modelData.series
                            readonly property bool tail: index === sc.c.options.length - 1 || sc.c.options[index + 1].series !== modelData.series
                            width: sc.width
                            spacing: 2
                            StyledText { visible: opt.head && !!opt.modelData.series; width: parent.width; leftPadding: Ui.spacingS; topPadding: opt.index > 0 ? Ui.spacingM : 0; bottomPadding: Ui.spacingXS; text: opt.modelData.series || ""; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                            ListRow {
                                id: optRow
                                width: parent.width
                                height: optText.implicitHeight + Ui.spacingM * 2
                                first: opt.head
                                last: opt.tail
                                selected: opt.modelData.value === sc.c.value
                                restColor: Theme.surfaceContainerLow
                                onClicked: Roon.muse("dspSet", { oid: sc.c.oid, prop: sc.c.prop, value: opt.modelData.value })
                                Column {
                                    id: optText
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2
                                    StyledText { width: parent.width; text: opt.modelData.label !== undefined ? String(opt.modelData.label) : String(opt.modelData.value); font.pixelSize: Ui.fontSizeLarge; color: optRow.selected ? Theme.onSecondaryContainer : Theme.onSurface }
                                    StyledText { visible: !!opt.modelData.description; width: parent.width; text: opt.modelData.description || ""; color: optRow.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                                    LinkText { visible: !!opt.modelData.moreInfoUrl; text: "More info"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink(opt.modelData.moreInfoUrl) }
                                }
                            }
                        }
                    }
                }
            }

            // A 0..1 mix: Roon's slider with "Dry" and "Wet" at the ends and the share in percent.
            Component {
                id: mixComp
                ListRow {
                    id: mix
                    readonly property var c: slot.modelData.control
                    width: slot.width
                    height: mixCol.implicitHeight + Ui.spacingM * 2
                    interactive: false
                    first: root.isFirst(slot.index)
                    last: root.isLast(slot.index)
                    restColor: Theme.surfaceContainerLow
                    opacity: c.sensitive === false ? 0.38 : 1
                    Column {
                        id: mixCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Item {
                            width: parent.width
                            height: mixLabel.implicitHeight
                            StyledText { id: mixLabel; anchors.left: parent.left; anchors.right: pct.left; text: mix.c.label || ""; font.pixelSize: Ui.fontSizeMedium }
                            StyledText { id: pct; anchors.right: parent.right; text: Math.round((slider.shownValue || 0) * 100) + "%"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                        StyledText { visible: !!mix.c.help; width: parent.width; text: mix.c.help || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                        DSlider {
                            id: slider
                            width: parent.width
                            enabled: mix.c.sensitive !== false
                            from: mix.c.min !== undefined ? mix.c.min : 0
                            to: mix.c.max !== undefined ? mix.c.max : 1
                            value: mix.c.value || 0
                            onReleased: v => Roon.muse("dspSet", { oid: mix.c.oid, prop: mix.c.prop, value: Math.round(v * 100) / 100 })
                        }
                        Item {
                            width: parent.width
                            height: dry.implicitHeight
                            StyledText { id: dry; text: mix.c.minLabel || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                            StyledText { anchors.right: parent.right; text: mix.c.maxLabel || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                    }
                }
            }

            Component {
                id: controlComp
                ListRow {
                    id: row
                    readonly property var modelData: slot.modelData.control
                    readonly property bool live: modelData.sensitive !== false
                    width: slot.width
                    interactive: modelData.type === "switch" && live
                    // Compact windows put a dropdown or number field under its label instead of squeezing the label.
                    readonly property bool stacked: Ui.compact && modelData.type !== "switch"
                    height: stacked ? texts.implicitHeight + ctl.height + Ui.spacingM * 2 + Ui.spacingS
                                    : Math.max(56, texts.implicitHeight + Ui.spacingM * 2)
                    first: root.isFirst(slot.index)
                    last: root.isLast(slot.index)
                    restColor: Theme.surfaceContainerLow
                    onClicked: if (modelData.type === "switch") Roon.muse("dspSet", { oid: modelData.oid, prop: modelData.prop, value: !modelData.value })
                    Column {
                        id: texts
                        x: 0
                        opacity: row.live ? 1 : 0.38
                        width: row.stacked ? parent.width : parent.width - ctl.width - Ui.spacingL
                        y: row.stacked ? Ui.spacingM : (parent.height - height) / 2
                        StyledText { width: parent.width; text: row.modelData.label || row.modelData.prop || ""; font.pixelSize: Ui.fontSizeMedium; elide: Text.ElideNone; wrapMode: Text.WordWrap }
                        StyledText {
                            width: parent.width
                            visible: !!row.modelData.help
                            text: row.modelData.help || ""
                            color: Theme.onSurfaceVariant
                            font.pixelSize: Ui.fontSizeSmall
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                        }
                        StyledText {
                            width: parent.width
                            visible: !!row.modelData.rangeHint
                            text: row.modelData.rangeHint || ""
                            color: Theme.onSurfaceVariant
                            font.pixelSize: Ui.fontSizeSmall
                        }
                    }
                    Loader {
                        id: ctl
                        enabled: row.live
                        opacity: row.live ? 1 : 0.38
                        x: row.stacked ? 0 : parent.width - width
                        y: row.stacked ? texts.y + texts.height + Ui.spacingS : (parent.height - height) / 2
                        sourceComponent: row.modelData.type === "switch" ? swComp : row.modelData.type === "number" ? numComp : row.modelData.type === "choice" ? choiceComp : null
                    }
                    Component {
                        id: swComp
                        DToggle {
                            checked: !!row.modelData.value
                            onToggled: on => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: on })
                        }
                    }
                    Component {
                        id: numComp
                        NumberField {
                            value: row.modelData.value === null || row.modelData.value === undefined ? 0 : row.modelData.value
                            from: row.modelData.min !== undefined ? row.modelData.min : -1e9
                            to: row.modelData.max !== undefined ? row.modelData.max : 1e9
                            step: row.modelData.step || 1
                            unit: row.modelData.unit || ""
                            onCommit: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: v })
                        }
                    }
                    Component {
                        id: choiceComp
                        ChoiceField {
                            fieldWidth: Math.min(240, row.width - Ui.spacingL * 2)
                            options: row.modelData.options || []
                            value: row.modelData.value
                            onChoose: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: v })
                        }
                    }
                }
            }
        }
    }
}
