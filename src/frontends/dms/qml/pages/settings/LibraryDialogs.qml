import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Settings > Library pages that open from the Library tab: "Un-merge artists" / "Un-merge compositions"
// (component_unmerge_*_settings), "Edit genre mappings" (component_edit_genre_mappings, its help popup
// win_genre_mapping_help and dialog_edit_genre_mapping), and the audio analysis dialogs (the Off / Fast
// confirmations, dialog_audio_analysis_mode, dialog_background_work_schedule). Data: libraryMappings after
// libraryMappingsLoad {what}, editPicker {kind: "genres"} for the genre tree, libraryMaintenance.analysis.
Item {
    id: root
    readonly property var lm: Roon.libraryMappings || ({})
    readonly property var an: Roon.libraryMaintenance.analysis || ({})
    // Screenshot hooks (SettingsPage.openDialog "lib-<name>").
    function hook(h) {
        if (h === "unmerge-artists") openUnmerge("artist");
        else if (h === "unmerge-works") openUnmerge("work");
        else if (h === "genres") openGenres();
        else if (h === "genre-edit") { openGenres(); editMapping.get().begin((lm.genres || [])[0] || { fileGenre: "J-Pop" }); }
        else if (h === "genre-help") { openGenres(); genreHelp.get().open(); }
        else if (h === "mode") openMode();
        else if (h === "schedule") openSchedule();
        else if (h === "fast") chooseSpeed("Fast", 4);
    }
    function openUnmerge(kind) { unmerge.get().kind = kind; unmerge.get().filter = ""; Roon.muse("libraryMappingsLoad", { what: kind === "artist" ? "artists" : "works" }); unmerge.get().open(); }
    function openGenres() { genres.get().filter = ""; Roon.muse("libraryMappingsLoad", { what: "genres" }); genres.get().open(); }
    function hourText(sec) { const h = Math.floor((sec || 0) / 3600) % 24; return (h % 12 === 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM"); }
    function scheduleText() { return an.scheduleDisabled ? "Schedule disabled" : "Current schedule: " + hourText(an.scheduleStart) + "-" + hourText(an.scheduleEnd); }
    // Background analysis speed with Roon's confirmations for Off and Fast.
    function chooseSpeed(v, cores) {
        if (v === "Off") { speedConfirm.get().next = { speed: "Off" }; speedConfirm.get().message = "Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working. Do you want to turn it off now?"; speedConfirm.get().open(); }
        else if (v === "Fast") { speedConfirm.get().next = { speed: "Fast", parallel: cores || an.parallel || 1 }; speedConfirm.get().message = "Fast audio analysis requires substantial resources and may cause your PC's fan to run. Do you want to turn it on now?"; speedConfirm.get().open(); }
        else Roon.muse("analysisSet", { speed: v });
    }
    function chooseOnDemand(v) {
        if (v === "Off") onDemandConfirm.get().open();
        else Roon.muse("analysisSet", { onDemand: v });
    }
    function openMode() { mode.get().pick = an.speed === "Scheduled" ? "Scheduled" : "Unscheduled"; mode.get().speed = an.speed && an.speed !== "Scheduled" ? an.speed : "Normal"; mode.get().open(); }
    function openSchedule() { work.get().seed(); work.get().open(); }
    // "Fast (N cores)" values for the dropdowns: Roon lists one per core count it allows.
    readonly property var speedOptions: {
        const o = [{ value: "Off", label: "Off" }, { value: "Normal", label: "Throttled" }];
        const max = an.parallelSupported ? Math.max(1, an.parallelMax || 1) : 1;
        for (let n = 1; n <= max; n++) o.push({ value: "Fast:" + n, label: n === 1 ? "Fast (1 core)" : "Fast (" + n + " cores)" });
        return o;
    }

    // An hour (1..12) with AM / PM, as 0..23.
    component HourPick: Row {
        id: hp
        property int h24
        signal picked(int h)
        spacing: Style.spacingS
        ChoiceField { fieldWidth: 80; options: Array.from({ length: 12 }, (_, i) => ({ value: i + 1, label: String(i + 1) })); value: hp.h24 % 12 === 0 ? 12 : hp.h24 % 12; onChoose: v => hp.picked((v % 12) + (hp.h24 >= 12 ? 12 : 0)) }
        ConnectedButtonGroup { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Style.buttonHeightXS; value: hp.h24 >= 12 ? "pm" : "am"; options: [{ text: "AM", value: "am" }, { text: "PM", value: "pm" }]
            onSelected: v => hp.picked((hp.h24 % 12) + (v === "pm" ? 12 : 0)) }
    }
    // One side of a mapping: picture and name.
    component Who: Row {
        id: who
        property var o
        property bool round: true
        property real nameWidth: 120
        spacing: Style.spacingS
        Rectangle {
            width: 40; height: 40; radius: who.round ? 20 : Style.cornerRadiusXS; clip: true
            color: Style.secondaryContainer
            anchors.verticalCenter: parent.verticalCenter
            Image { anchors.fill: parent; source: who.o && who.o.image ? Ui.imageSource(Roon.artUrl(who.o.image, 80)) : ""; fillMode: Image.PreserveAspectCrop; visible: status === Image.Ready }
        }
        LineText { width: who.nameWidth; anchors.verticalCenter: parent.verticalCenter; text: who.o ? who.o.name || "" : "" }
    }
    // --- Un-merge artists / compositions --------------------------------------------------------
    Lazy {
        id: unmerge
        LoomDialog {
            id: unmerge
            property string kind: "artist"
            property string filter: ""
            readonly property var rows: ((kind === "artist" ? root.lm.artists : root.lm.works) || []).filter(r => filter === "" || ((r.source.name || "") + " " + (r.target.name || "")).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
            heading: kind === "artist" ? "Un-merge artists" : "Un-merge compositions"
            dialogWidth: 640
            bodySpacing: 2
            DSearchField { width: parent.width; placeholderText: unmerge.kind === "artist" ? "Filter artists" : "Filter compositions"; onTextEdited: unmerge.filter = text }
            LoadingState { compact: true; visible: !!root.lm.loading; width: parent.width }
            Repeater {
                model: unmerge.rows
                delegate: ListRow {
                    id: ur
                    required property var modelData
                    required property int index
                    width: unmerge.availableWidth
                    // On a phone the two names stand on lines of their own: beside each other they ran into the button.
                    readonly property bool stacked: Ui.compact
                    readonly property real room: width - Style.spacingL * 2 - unmergeBtn.width - Style.spacingS
                    readonly property real nameWidth: stacked ? room - arrow.width - Style.spacingS * 2 - 40 : (room - arrow.width - Style.spacingS * 4 - 80) / 2
                    height: stacked ? 112 : 64
                    interactive: false
                    first: index === 0
                    last: index === unmerge.rows.length - 1
                    Who { id: src; o: ur.modelData.source; round: unmerge.kind === "artist"; nameWidth: ur.nameWidth
                        x: ur.stacked ? arrow.width + Style.spacingS : 0; y: ur.stacked ? Style.spacingM : (parent.height - height) / 2 }
                    DIcon { id: arrow; size: Style.iconSize; name: "arrow_forward"; color: Style.onSurfaceVariant
                        x: ur.stacked ? 0 : src.width + Style.spacingS; y: ur.stacked ? tgt.y + (tgt.height - height) / 2 : (parent.height - height) / 2 }
                    Who { id: tgt; o: ur.modelData.target; round: unmerge.kind === "artist"; nameWidth: ur.nameWidth
                        x: arrow.x + arrow.width + Style.spacingS; y: ur.stacked ? parent.height - height - Style.spacingM : (parent.height - height) / 2 }
                    LoomButton { id: unmergeBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "text"; text: "Unmerge"; buttonHeight: Style.buttonHeightXS
                        onClicked: Roon.muse("unmerge", { kind: unmerge.kind, sources: [ur.modelData.source.oid] }) }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: unmerge.close() } ]
            onClosed: Roon.muse("libraryMappingsClear")
        }
    }

    // --- Edit genre mappings ------------------------------------------------------------------
    Lazy {
        id: genres
        LoomDialog {
            id: genres
            property string filter: ""
            readonly property var rows: (root.lm.genres || []).filter(r => filter === "" || String(r.fileGenre).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
            heading: "Edit genre mappings"
            dialogWidth: 640
            bodySpacing: 2
            Row {
                width: parent.width
                spacing: Style.spacingS
                DSearchField { width: parent.width - helpBtn.width - Style.spacingS; placeholderText: "Filter genres"; onTextEdited: genres.filter = text }
                LoomIconButton { id: helpBtn; iconName: "help"; tooltipText: "Help"; anchors.verticalCenter: parent.verticalCenter; onClicked: genreHelp.get().open() }
            }
            Row {
                width: parent.width
                topPadding: Style.spacingS
                LineText { width: parent.width / 2; text: "Genres from your files"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                LineText { width: parent.width / 2; text: "Genres in Loom"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            }
            LoadingState { compact: true; visible: !!root.lm.loading; width: parent.width }
            Repeater {
                model: genres.rows
                delegate: ListRow {
                    id: gr
                    required property var modelData
                    required property int index
                    width: genres.availableWidth
                    height: 52
                    first: index === 0
                    last: index === genres.rows.length - 1
                    onClicked: editMapping.get().begin(gr.modelData)
                    LineText { width: parent.width / 2 - 20; anchors.verticalCenter: parent.verticalCenter; text: gr.modelData.fileGenre; color: gr.modelData.edited ? Style.primary : Style.onSurface }
                    DIcon { x: parent.width / 2 - 28; anchors.verticalCenter: parent.verticalCenter; name: "arrow_forward"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant }
                    LineText { x: parent.width / 2; width: parent.width / 2 - 80; anchors.verticalCenter: parent.verticalCenter
                        text: gr.modelData.hidden ? "Hidden" : (gr.modelData.genre && (gr.modelData.genre.name || gr.modelData.genre)) || ""
                        color: gr.modelData.edited ? Style.primary : gr.modelData.hidden ? Style.onSurfaceVariant : Style.onSurface }
                    LoomButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "text"; text: "Edit"; buttonHeight: Style.buttonHeightXS; onClicked: editMapping.get().begin(gr.modelData) }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: genres.close() } ]
            onClosed: Roon.muse("libraryMappingsClear")
        }
    }
    Lazy {
        id: genreHelp
        LoomDialog {
            id: genreHelp
            heading: "Genre mapping"
            LineText { width: parent.width; text: "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This ensures everything is organized properly."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText { width: parent.width; textFormat: Text.StyledText; text: "These mappings only affect how your genres are displayed in Loom, and <b>Your files are not modified.</b>"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText { width: parent.width; text: "Note that to see mapped Genres in Loom, you will need to choose \"Show Genres From File tags\" in Import settings."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: genreHelp.close() } ]
        }
    }
    // dialog_edit_genre_mapping: Hide, Set to default, the Roon genre tree with a filter, Save / Cancel.
    Lazy {
        id: editMapping
        LoomDialog {
            id: editMapping
            property var row: null
            property var chosen: null
            readonly property var pk: Roon.editPicker || ({})
            readonly property var tree: pk.kind === "genres" ? pk.items || [] : []
            heading: row ? row.fileGenre : ""
            dialogWidth: 520
            bodySpacing: Style.spacingS
            function begin(r) { row = r; chosen = null; Roon.muse("editPicker", { kind: "genres", filter: "" }); open(); }
            Row {
                spacing: Style.spacingS
                LoomButton { variant: "tonal"; iconName: "visibility_off"; text: "Hide"; buttonHeight: Style.buttonHeightXS; onClicked: { Roon.muse("genreMappingHide", { fileGenre: editMapping.row.fileGenre }); editMapping.close(); } }
                LoomButton { visible: !!editMapping.row && !!editMapping.row.edited; variant: "text"; text: "Set to default"; buttonHeight: Style.buttonHeightXS
                    onClicked: { Roon.muse("genreMappingReset", { fileGenre: editMapping.row.fileGenre, genre: editMapping.row.genre && editMapping.row.genre.oid ? editMapping.row.genre.oid : editMapping.row.genre }); editMapping.close(); } }
            }
            DSearchField { width: parent.width; placeholderText: "Filter Roon genres"; onTextEdited: Roon.muse("editPicker", { kind: "genres", filter: text }) }
            Column {
                width: parent.width
                spacing: 2
                Repeater {
                    model: editMapping.tree
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: 40
                        selected: !!editMapping.chosen && editMapping.chosen.oid === modelData.oid
                        first: index === 0
                        last: index === editMapping.tree.length - 1
                        onClicked: editMapping.chosen = modelData
                        LineText { x: (modelData.level || 0) * Style.spacingL; anchors.verticalCenter: parent.verticalCenter; text: modelData.name || "Genre" }
                    }
                }
            }
            LineText { width: parent.width; text: editMapping.chosen ? editMapping.chosen.name : "Select genre above"; color: editMapping.chosen ? Style.onSurface : Style.onSurfaceVariant; font.weight: Style.fontWeightMedium }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: editMapping.close() },
                LoomButton { variant: "filled"; text: "Save"; enabled: !!editMapping.chosen; onClicked: { Roon.muse("genreMappingSet", { fileGenre: editMapping.row.fileGenre, genre: editMapping.chosen.oid }); editMapping.close(); } }
            ]
            onClosed: Roon.muse("editPickerClear")
        }
    }

    // --- audio analysis -----------------------------------------------------------------------
    Lazy {
        id: speedConfirm
        ConfirmDialog {
            property var next
            heading: "Background audio analysis"
            confirmText: "Yes"; cancelText: "No"
            onConfirmed: Roon.muse("analysisSet", next)
        }
    }
    Lazy {
        id: onDemandConfirm
        ConfirmDialog {
            heading: "On-demand audio analysis"
            message: "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working. Do you want to turn it off now?"
            confirmText: "Yes"; cancelText: "No"
            onConfirmed: Roon.muse("analysisSet", { onDemand: "Off" })
        }
    }
    // dialog_audio_analysis_mode: Scheduled (Recommended) or Unscheduled with its speed.
    Lazy {
        id: mode
        LoomDialog {
            id: mode
            property string pick: "Scheduled"
            property string speed: "Normal"
            heading: "Background audio analysis"
            LineText { width: parent.width; text: "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            component Box: ListRow {
                id: box
                property string value
                property string title
                property string text
                property bool withSchedule: false
                property bool withSpeed: false
                width: parent ? parent.width : 0
                height: boxCol.implicitHeight + Style.spacingL * 2
                first: true; last: true
                selected: mode.pick === value
                onClicked: mode.pick = value
                DIcon { id: radio; size: Style.iconSize; anchors.top: parent.top; anchors.topMargin: Style.spacingL; name: mode.pick === box.value ? "radio_button_checked" : "radio_button_unchecked"; color: Style.primary }
                Column {
                    id: boxCol
                    anchors.left: radio.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    LineText { width: parent.width; text: box.title; font.pixelSize: Style.fontSizeLarge }
                    LineText { width: parent.width; text: box.text; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    LinkText { visible: box.withSchedule; text: root.scheduleText(); color: Style.primary; onActivated: root.openSchedule() }
                    ChoiceField { visible: box.withSpeed; fieldWidth: 200; options: root.speedOptions; value: mode.speed === "Fast" ? "Fast:" + (root.an.parallel || 1) : mode.speed; onChoose: v => mode.speed = v }
                }
            }
            Box { value: "Scheduled"; title: "Scheduled"; text: "Recommended - Audio files will be analyzed according to your background work schedule."; withSchedule: true }
            Box { value: "Unscheduled"; title: "Unscheduled"; text: "Analysis can happen at any time, including during playback."; withSpeed: true }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: mode.close() },
                LoomButton { variant: "filled"; text: "Save"; onClicked: {
                    mode.close();
                    if (mode.pick === "Scheduled") Roon.muse("analysisSet", { speed: "Scheduled" });
                    else if (String(mode.speed).startsWith("Fast:")) root.chooseSpeed("Fast", parseInt(String(mode.speed).slice(5)));
                    else root.chooseSpeed(mode.speed);
                } }
            ]
        }
    }
    // dialog_background_work_schedule: start and end hours with AM / PM, the 4-hour check, disable switch, reset.
    Lazy {
        id: work
        LoomDialog {
            id: work
            property int startH: 1
            property int endH: 5
            property bool disabled: false
            property string error: ""
            heading: "Background Work"
            function seed() { startH = Math.floor((root.an.scheduleStart || 0) / 3600) % 24; endH = Math.floor((root.an.scheduleEnd || 0) / 3600) % 24; disabled = !!root.an.scheduleDisabled; error = ""; }
            function span() { return ((endH - startH) + 24) % 24; }
            readonly property var hours: Array.from({ length: 12 }, (_, i) => ({ value: i + 1, label: String(i + 1) }))
            LineText { width: parent.width; textFormat: Text.StyledText; linkColor: Style.primary; onLinkActivated: l => Ui.openWebLink(l); wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant
                text: 'Configure when your server can run background metadata updates and maintenance processes.' }
            LineText { text: "Start time"; font.weight: Style.fontWeightMedium; opacity: work.disabled ? 0.38 : 1 }
            HourPick { enabled: !work.disabled; opacity: enabled ? 1 : 0.38; h24: work.startH; onPicked: h => { work.startH = h; work.error = ""; } }
            LineText { text: "To"; color: Style.onSurfaceVariant; opacity: work.disabled ? 0.38 : 1 }
            LineText { text: "End time"; font.weight: Style.fontWeightMedium; opacity: work.disabled ? 0.38 : 1 }
            HourPick { enabled: !work.disabled; opacity: enabled ? 1 : 0.38; h24: work.endH; onPicked: h => { work.endH = h; work.error = ""; } }
            LineText { visible: work.error !== ""; text: work.error; color: Style.error }
            DCheck { width: parent.width; text: "Disable schedule (run continuously)"; checked: work.disabled; onToggled: on => work.disabled = on }
            LinkText { text: "Reset to defaults"; color: Style.primary; onActivated: { work.startH = 1; work.endH = 5; work.disabled = false; work.error = ""; } }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: work.close() },
                LoomButton { variant: "filled"; text: "Save"; onClicked: {
                    if (!work.disabled && work.span() < 4) { work.error = "The window must be at least 4 hours long"; return; }
                    Roon.muse("analysisSet", { scheduleStart: work.startH * 3600, scheduleEnd: work.endH * 3600, scheduleDisabled: work.disabled });
                    work.close();
                } }
            ]
        }
    }
}
