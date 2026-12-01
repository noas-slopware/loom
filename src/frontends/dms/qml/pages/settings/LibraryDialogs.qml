import QtQuick
import Loom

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
        else if (h === "genre-edit") { openGenres(); editMapping.begin((lm.genres || [])[0] || { fileGenre: "J-Pop" }); }
        else if (h === "genre-help") { openGenres(); genreHelp.open(); }
        else if (h === "mode") openMode();
        else if (h === "schedule") openSchedule();
        else if (h === "fast") chooseSpeed("Fast", 4);
    }
    function openUnmerge(kind) { unmerge.kind = kind; unmerge.filter = ""; Roon.muse("libraryMappingsLoad", { what: kind === "artist" ? "artists" : "works" }); unmerge.open(); }
    function openGenres() { genres.filter = ""; Roon.muse("libraryMappingsLoad", { what: "genres" }); genres.open(); }
    function hourText(sec) { const h = Math.floor((sec || 0) / 3600) % 24; return (h % 12 === 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM"); }
    function scheduleText() { return an.scheduleDisabled ? "Schedule disabled" : "Current schedule: " + hourText(an.scheduleStart) + "-" + hourText(an.scheduleEnd); }
    // Background analysis speed with Roon's confirmations for Off and Fast.
    function chooseSpeed(v, cores) {
        if (v === "Off") { speedConfirm.next = { speed: "Off" }; speedConfirm.message = "Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working. Do you want to turn it off now?"; speedConfirm.open(); }
        else if (v === "Fast") { speedConfirm.next = { speed: "Fast", parallel: cores || an.parallel || 1 }; speedConfirm.message = "Fast audio analysis requires substantial resources and may cause your PC's fan to run. Do you want to turn it on now?"; speedConfirm.open(); }
        else Roon.muse("analysisSet", { speed: v });
    }
    function chooseOnDemand(v) {
        if (v === "Off") onDemandConfirm.open();
        else Roon.muse("analysisSet", { onDemand: v });
    }
    function openMode() { mode.pick = an.speed === "Scheduled" ? "Scheduled" : "Unscheduled"; mode.speed = an.speed === "Scheduled" ? "Normal" : an.speed; mode.open(); }
    function openSchedule() { work.seed(); work.open(); }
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
        spacing: Ui.spacingS
        ChoiceField { fieldWidth: 80; options: Array.from({ length: 12 }, (_, i) => ({ value: i + 1, label: String(i + 1) })); value: hp.h24 % 12 === 0 ? 12 : hp.h24 % 12; onChoose: v => hp.picked((v % 12) + (hp.h24 >= 12 ? 12 : 0)) }
        ConnectedButtonGroup { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; value: hp.h24 >= 12 ? "pm" : "am"; options: [{ text: "AM", value: "am" }, { text: "PM", value: "pm" }]
            onSelected: v => hp.picked((hp.h24 % 12) + (v === "pm" ? 12 : 0)) }
    }
    // One side of a mapping: picture and name.
    component Who: Row {
        id: who
        property var o
        property bool round: true
        property real nameWidth: 120
        spacing: Ui.spacingS
        Rectangle {
            width: 40; height: 40; radius: who.round ? 20 : Theme.radius("xs"); clip: true
            color: Theme.secondaryContainer
            anchors.verticalCenter: parent.verticalCenter
            Image { anchors.fill: parent; source: who.o && who.o.image ? Roon.artUrl(who.o.image, 80) : ""; fillMode: Image.PreserveAspectCrop; visible: status === Image.Ready }
        }
        StyledText { width: who.nameWidth; anchors.verticalCenter: parent.verticalCenter; text: who.o ? who.o.name || "" : "" }
    }
    // --- Un-merge artists / compositions --------------------------------------------------------
    DDialog {
        id: unmerge
        property string kind: "artist"
        property string filter: ""
        readonly property var rows: ((kind === "artist" ? root.lm.artists : root.lm.works) || []).filter(r => filter === "" || ((r.source.name || "") + " " + (r.target.name || "")).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
        heading: kind === "artist" ? "Un-merge artists" : "Un-merge compositions"
        dialogWidth: 640
        bodySpacing: 2
        DTextField { width: parent.width; placeholder: unmerge.kind === "artist" ? "Filter artists" : "Filter compositions"; onEdited: unmerge.filter = text }
        StyledText { visible: !!root.lm.loading; text: "Loading"; color: Theme.onSurfaceVariant; topPadding: Ui.spacingS }
        Repeater {
            model: unmerge.rows
            delegate: ListRow {
                id: ur
                required property var modelData
                required property int index
                width: unmerge.availableWidth
                height: 64
                interactive: false
                first: index === 0
                last: index === unmerge.rows.length - 1
                Who { id: src; o: ur.modelData.source; round: unmerge.kind === "artist"; nameWidth: Math.max(60, (ur.width - 260) / 2); anchors.verticalCenter: parent.verticalCenter }
                DIcon { id: arrow; anchors.left: src.right; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; name: "arrow_forward"; color: Theme.onSurfaceVariant }
                Who { anchors.left: arrow.right; anchors.leftMargin: Ui.spacingS; o: ur.modelData.target; round: unmerge.kind === "artist"; nameWidth: Math.max(60, (ur.width - 260) / 2); anchors.verticalCenter: parent.verticalCenter }
                DButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "text"; text: "Unmerge"; buttonHeight: Ui.buttonHeightXS
                    onClicked: Roon.muse("unmerge", { kind: unmerge.kind, sources: [ur.modelData.source.oid] }) }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: unmerge.close() } ]
        onClosed: Roon.muse("libraryMappingsClear")
    }

    // --- Edit genre mappings ------------------------------------------------------------------
    DDialog {
        id: genres
        property string filter: ""
        readonly property var rows: (root.lm.genres || []).filter(r => filter === "" || String(r.fileGenre).toLowerCase().indexOf(filter.toLowerCase()) >= 0)
        heading: "Edit genre mappings"
        dialogWidth: 640
        bodySpacing: 2
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DTextField { width: parent.width - helpBtn.width - Ui.spacingS; placeholder: "Filter genres"; onEdited: genres.filter = text }
            DIconButton { id: helpBtn; icon: "help"; tooltip: "Help"; anchors.verticalCenter: parent.verticalCenter; onClicked: genreHelp.open() }
        }
        Row {
            width: parent.width
            topPadding: Ui.spacingS
            StyledText { width: parent.width / 2; text: "Genres from your files"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            StyledText { width: parent.width / 2; text: "Genres in Roon"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
        }
        StyledText { visible: !!root.lm.loading; text: "Loading"; color: Theme.onSurfaceVariant }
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
                onClicked: editMapping.begin(gr.modelData)
                StyledText { width: parent.width / 2 - 20; anchors.verticalCenter: parent.verticalCenter; text: gr.modelData.fileGenre; color: gr.modelData.edited ? Theme.primary : Theme.onSurface }
                DIcon { x: parent.width / 2 - 28; anchors.verticalCenter: parent.verticalCenter; name: "arrow_forward"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant }
                StyledText { x: parent.width / 2; width: parent.width / 2 - 80; anchors.verticalCenter: parent.verticalCenter
                    text: gr.modelData.hidden ? "Hidden" : (gr.modelData.genre && (gr.modelData.genre.name || gr.modelData.genre)) || ""
                    color: gr.modelData.edited ? Theme.primary : gr.modelData.hidden ? Theme.onSurfaceVariant : Theme.onSurface }
                DButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "text"; text: "Edit"; buttonHeight: Ui.buttonHeightXS; onClicked: editMapping.begin(gr.modelData) }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: genres.close() } ]
        onClosed: Roon.muse("libraryMappingsClear")
    }
    DDialog {
        id: genreHelp
        heading: "Genre mapping"
        StyledText { width: parent.width; text: "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This ensures everything is organized properly."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; textFormat: Text.StyledText; text: "These mappings only affect how your genres are displayed in Roon, and <b>Your files are not modified.</b>"; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; text: "Note that to see mapped Genres in Roon, you will need to choose \"Show Genres From File tags\" in Import settings."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: genreHelp.close() } ]
    }
    // dialog_edit_genre_mapping: Hide, Set to default, the Roon genre tree with a filter, Save / Cancel.
    DDialog {
        id: editMapping
        property var row: null
        property var chosen: null
        readonly property var pk: Roon.editPicker || ({})
        readonly property var tree: pk.kind === "genres" ? pk.items || [] : []
        heading: row ? row.fileGenre : ""
        dialogWidth: 520
        bodySpacing: Ui.spacingS
        function begin(r) { row = r; chosen = null; Roon.muse("editPicker", { kind: "genres", filter: "" }); open(); }
        Row {
            spacing: Ui.spacingS
            DButton { variant: "tonal"; iconName: "visibility_off"; text: "Hide"; buttonHeight: Ui.buttonHeightXS; onClicked: { Roon.muse("genreMappingHide", { fileGenre: editMapping.row.fileGenre }); editMapping.close(); } }
            DButton { visible: !!editMapping.row && !!editMapping.row.edited; variant: "text"; text: "Set to default"; buttonHeight: Ui.buttonHeightXS
                onClicked: { Roon.muse("genreMappingReset", { fileGenre: editMapping.row.fileGenre, genre: editMapping.row.genre && editMapping.row.genre.oid ? editMapping.row.genre.oid : editMapping.row.genre }); editMapping.close(); } }
        }
        DTextField { width: parent.width; placeholder: "Filter Roon genres"; onEdited: Roon.muse("editPicker", { kind: "genres", filter: text }) }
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
                    StyledText { x: (modelData.level || 0) * Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; text: modelData.name || "Genre" }
                }
            }
        }
        StyledText { width: parent.width; text: editMapping.chosen ? editMapping.chosen.name : "Select genre above"; color: editMapping.chosen ? Theme.onSurface : Theme.onSurfaceVariant; font.weight: Ui.fontWeightMedium }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: editMapping.close() },
            DButton { variant: "filled"; text: "Save"; enabled: !!editMapping.chosen; onClicked: { Roon.muse("genreMappingSet", { fileGenre: editMapping.row.fileGenre, genre: editMapping.chosen.oid }); editMapping.close(); } }
        ]
        onClosed: Roon.muse("editPickerClear")
    }

    // --- audio analysis -----------------------------------------------------------------------
    ConfirmDialog {
        id: speedConfirm
        property var next
        heading: "Background audio analysis"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: Roon.muse("analysisSet", next)
    }
    ConfirmDialog {
        id: onDemandConfirm
        heading: "On-demand audio analysis"
        message: "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working. Do you want to turn it off now?"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: Roon.muse("analysisSet", { onDemand: "Off" })
    }
    // dialog_audio_analysis_mode: Scheduled (Recommended) or Unscheduled with its speed.
    DDialog {
        id: mode
        property string pick: "Scheduled"
        property string speed: "Normal"
        heading: "Background audio analysis"
        StyledText { width: parent.width; text: "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        component Box: ListRow {
            id: box
            property string value
            property string title
            property string text
            property bool withSchedule: false
            property bool withSpeed: false
            width: parent ? parent.width : 0
            height: boxCol.implicitHeight + Ui.spacingL * 2
            first: true; last: true
            selected: mode.pick === value
            onClicked: mode.pick = value
            DIcon { id: radio; anchors.top: parent.top; anchors.topMargin: Ui.spacingL; name: mode.pick === box.value ? "radio_button_checked" : "radio_button_unchecked"; color: Theme.primary }
            Column {
                id: boxCol
                anchors.left: radio.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingXS
                StyledText { width: parent.width; text: box.title; font.pixelSize: Ui.fontSizeLarge }
                StyledText { width: parent.width; text: box.text; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                LinkText { visible: box.withSchedule; text: root.scheduleText(); color: Theme.primary; onActivated: root.openSchedule() }
                ChoiceField { visible: box.withSpeed; fieldWidth: 200; options: root.speedOptions; value: mode.speed === "Fast" ? "Fast:" + (root.an.parallel || 1) : mode.speed; onChoose: v => mode.speed = v }
            }
        }
        Box { value: "Scheduled"; title: "Scheduled"; text: "Recommended - Audio files will be analyzed according to your background work schedule."; withSchedule: true }
        Box { value: "Unscheduled"; title: "Unscheduled"; text: "Analysis can happen at any time, including during playback."; withSpeed: true }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: mode.close() },
            DButton { variant: "filled"; text: "Save"; onClicked: {
                mode.close();
                if (mode.pick === "Scheduled") Roon.muse("analysisSet", { speed: "Scheduled" });
                else if (String(mode.speed).startsWith("Fast:")) root.chooseSpeed("Fast", parseInt(String(mode.speed).slice(5)));
                else root.chooseSpeed(mode.speed);
            } }
        ]
    }
    // dialog_background_work_schedule: start and end hours with AM / PM, the 4-hour check, disable switch, reset.
    DDialog {
        id: work
        property int startH: 1
        property int endH: 5
        property bool disabled: false
        property string error: ""
        heading: "Background Work"
        function seed() { startH = Math.floor((root.an.scheduleStart || 0) / 3600) % 24; endH = Math.floor((root.an.scheduleEnd || 0) / 3600) % 24; disabled = !!root.an.scheduleDisabled; error = ""; }
        function span() { return ((endH - startH) + 24) % 24; }
        readonly property var hours: Array.from({ length: 12 }, (_, i) => ({ value: i + 1, label: String(i + 1) }))
        StyledText { width: parent.width; textFormat: Text.StyledText; linkColor: Theme.primary; onLinkActivated: l => Ui.openWebLink(l); wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
            text: 'Configure when your server can run background metadata updates and maintenance processes. <a href="http://go.roonlabs.com/Roon/Help_BackgroundWork">Learn more</a>' }
        StyledText { text: "Start time"; font.weight: Ui.fontWeightMedium; opacity: work.disabled ? 0.38 : 1 }
        HourPick { enabled: !work.disabled; opacity: enabled ? 1 : 0.38; h24: work.startH; onPicked: h => { work.startH = h; work.error = ""; } }
        StyledText { text: "To"; color: Theme.onSurfaceVariant; opacity: work.disabled ? 0.38 : 1 }
        StyledText { text: "End time"; font.weight: Ui.fontWeightMedium; opacity: work.disabled ? 0.38 : 1 }
        HourPick { enabled: !work.disabled; opacity: enabled ? 1 : 0.38; h24: work.endH; onPicked: h => { work.endH = h; work.error = ""; } }
        StyledText { visible: work.error !== ""; text: work.error; color: Theme.error }
        DCheck { width: parent.width; text: "Disable schedule (run continuously)"; checked: work.disabled; onToggled: on => work.disabled = on }
        LinkText { text: "Reset to defaults"; color: Theme.primary; onActivated: { work.startH = 1; work.endH = 5; work.disabled = false; work.error = ""; } }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: work.close() },
            DButton { variant: "filled"; text: "Save"; onClicked: {
                if (!work.disabled && work.span() < 4) { work.error = "The window must be at least 4 hours long"; return; }
                Roon.muse("analysisSet", { scheduleStart: work.startH * 3600, scheduleEnd: work.endH * 3600, scheduleDisabled: work.disabled });
                work.close();
            } }
        ]
    }
}
