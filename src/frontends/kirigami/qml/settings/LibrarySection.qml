import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Library, as Roon's pane: the rows "Import settings", "Un-merge artists", "Un-merge compositions", "Genre mappings"
// and "Skipped files" (each opens its own page, shown by the Library service's Is*Supported flags), "Library maintenance",
// the audio analysis rows (speed, or the Scheduled / Unscheduled mode dialog when the Core schedules background work,
// on-demand analysis) and the "Background Work" schedule. maintenanceLoad / importSettingsLoad / libraryMappingsLoad
// fill libraryMaintenance and libraryMappings; changes go out as libraryCleanUp and analysisSet.
ColumnLayout {
    id: root
    readonly property var lm: Roon.libraryMaintenance || ({})
    readonly property var counts: lm.counts || ({})
    readonly property var an: lm.analysis || ({})
    readonly property var imp: lm.import || ({})
    readonly property var sup: Roon.libraryMappings.supported || ({})
    readonly property int junk: (counts.deleted || 0) + (counts.unconfigured || 0) + (counts.disabled || 0)
    // The Core schedules background work when it reports a schedule window (Settings.BackgroundWorkScheduled*).
    // loomd says it (analysis.schedulingEnabled); older answers are told by the window's fields.
    readonly property bool scheduling: an.schedulingEnabled !== undefined ? !!an.schedulingEnabled : (an.scheduleStart !== undefined && an.scheduleEnd !== undefined)
    readonly property bool scheduleOff: !!an.scheduleDisabled
    readonly property var alertItems: Roon.alerts.items || []
    // The last successful run is older than the threshold (analysis.stale, as of the publish), or the alert says so.
    readonly property bool stale: !!an.stale || alertItems.some(a => a.kind === "bgworkStale")
    // "Analyzing: <done> / <total>" while the Core's audio analysis works (analysis.working / completedItems / totalItems).
    readonly property var progress: {
        if (an.working && (Number(an.totalItems) || 0) > 0)
            return { done: Number(an.completedItems) || 0, total: Number(an.totalItems) || 0 };
        const a = alertItems.find(x => x.kind === "analysis");
        return a ? a.progress : null;
    }
    property var pendingChoice: null
    property string pendingKind: ""
    spacing: 0

    Component.onCompleted: {
        Roon.muse("maintenanceLoad");
        Roon.muse("importSettingsLoad");
        Roon.muse("libraryMappingsLoad");
    }
    function n(v, one, many) { return v === 1 ? one : many.replace("N", String(v)); }
    function open(comp, name) { if (Router.window) Router.window.pushNav(comp, name, {}, {}); }

    // ---- hours and the speed choices
    function hourText(sec) {
        const h = Math.floor((sec || 0) / 3600) % 24, m = Math.floor(((sec || 0) % 3600) / 60);
        return (h % 12 === 0 ? 12 : h % 12) + (m > 0 ? ":" + (m < 10 ? "0" : "") + m : "") + (h < 12 ? " AM" : " PM");
    }
    function scheduleLine() { return scheduleOff ? "Schedule disabled" : "Current schedule: " + hourText(an.scheduleStart) + "-" + hourText(an.scheduleEnd); }
    // "Paused until <hour>" while the schedule is on and the clock is outside its window.
    function pausedUntil() {
        if (an.pausedUntilText !== undefined)
            return an.pausedUntilText;           // loomd: shown while working, Scheduled and outside the window
        if (!scheduling || scheduleOff || an.speed !== "Scheduled") return "";
        const now = new Date(), sec = now.getHours() * 3600 + now.getMinutes() * 60;
        const s = an.scheduleStart, e = an.scheduleEnd;
        const inside = s < e ? (sec >= s && sec < e) : (sec >= s || sec < e);
        return inside ? "" : "Paused until " + hourText(s);
    }
    function speedChoices() {
        const list = [{ text: "Off", speed: "Off", parallel: 0 }, { text: "Throttled", speed: "Normal", parallel: 0 }];
        if (!an.parallelSupported) {
            list.push({ text: "Fast", speed: "Fast", parallel: 0 });
            return list;
        }
        const max = Math.max(1, an.parallelMax || 1), set = [1];
        for (let k = 2; k < max; k *= 2) set.push(k);
        if (an.parallel > 0 && set.indexOf(an.parallel) < 0) set.push(an.parallel);
        if (set.indexOf(max) < 0) set.push(max);
        set.sort((a, b) => a - b).forEach(k => list.push({ text: "Fast (" + k + (k === 1 ? " core)" : " cores)"), speed: "Fast", parallel: k }));
        return list;
    }
    function speedIndex(list) {
        const i = list.findIndex(c => c.speed === an.speed && (c.speed !== "Fast" || c.parallel === 0 || c.parallel === an.parallel));
        return i >= 0 ? i : 0;
    }
    function applySpeed(c) {
        Roon.muse("analysisSet", c.speed === "Fast" && c.parallel > 0 ? { speed: "Fast", parallel: c.parallel } : { speed: c.speed });
    }
    // Choosing Off or Fast asks first (Roon's "Background audio analysis" confirmation).
    function chooseSpeed(c) {
        if (c.speed === "Off" || c.speed === "Fast") { pendingKind = "speed"; pendingChoice = c; confirm.open(); }
        else applySpeed(c);
    }
    readonly property var onDemandChoices: [{ text: "Off", value: "Off" }, { text: "Throttled", value: "Normal" }, { text: "Fast", value: "Fast" }]
    function chooseOnDemand(c) {
        if (c.value === "Off") { pendingKind = "ondemand"; pendingChoice = c; confirm.open(); }
        else Roon.muse("analysisSet", { onDemand: c.value });
    }

    // Screenshot and deep-link hook: names of the pages and dialogs of this tab.
    function openDialog(which) {
        if (which === "importsettings") open(importComp, "importsettings");
        else if (which === "unmergeartists") open(unmergeArtistsComp, "unmergeartists");
        else if (which === "unmergecompositions") open(unmergeWorksComp, "unmergecompositions");
        else if (which === "genremappings") open(genreComp, "genremappings");
        else if (which === "genremappingedit" || which === "genremappinghelp") { open(genreComp, "genremappings"); shotTimer.which = which; shotTimer.restart(); }
        else if (which === "skipped") open(skippedComp, "skippedfiles");
        else if (which === "analysismode") modeDialog.openNow();
        else if (which === "backgroundwork") workDialog.openNow();
        else if (which === "analysisconfirm") { pendingKind = "speed"; pendingChoice = { text: "Off", speed: "Off", parallel: 0 }; confirm.open(); }
        else if (which === "cleanup") cleanConfirm.open();
    }

    Timer {
        id: shotTimer
        property string which
        interval: 900
        onTriggered: { const it = Router.window ? Router.window.pageStack.currentItem : null; if (it) { if (which === "genremappinghelp" && it.shotHelp) it.shotHelp(); else if (it.shotEdit) it.shotEdit(); } }
    }

    // ---- the rows
    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormButtonDelegate {
            visible: !!root.sup.settings
            text: "Import settings"
            description: "Settings relating to how your music files are imported into Roon."
            icon.name: "configure"
            onClicked: root.open(importComp, "importsettings")
        }
        FormCard.FormDelegateSeparator { visible: !!root.sup.settings && !!root.sup.performers }
        FormCard.FormButtonDelegate {
            visible: !!root.sup.performers
            text: "Un-merge artists"
            description: "This allows you to un-merge artists previously merged via editing."
            icon.name: "system-users"
            onClicked: root.open(unmergeArtistsComp, "unmergeartists")
        }
        FormCard.FormDelegateSeparator { visible: !!root.sup.works }
        FormCard.FormButtonDelegate {
            visible: !!root.sup.works
            text: "Un-merge compositions"
            description: "This allows you to un-merge works previously merged via editing."
            icon.name: "view-media-playlist"
            onClicked: root.open(unmergeWorksComp, "unmergecompositions")
        }
        FormCard.FormDelegateSeparator { visible: !!root.sup.genres }
        FormCard.FormButtonDelegate {
            visible: !!root.sup.genres
            enabled: root.imp.UseLocalGenres !== false
            text: "Genre mappings"
            description: root.imp.UseLocalGenres === false ? "In order to use this feature, \"Use genres from file tags\" must be enabled in import settings."
                                                           : "Map genres embedded in your music files to genres within Roon."
            icon.name: "tag"
            onClicked: root.open(genreComp, "genremappings")
        }
        FormCard.FormDelegateSeparator { visible: !!root.sup.skippedFiles }
        FormCard.FormButtonDelegate {
            visible: !!root.sup.skippedFiles
            text: "Skipped files"
            description: "See a list of files that Roon skipped while importing."
            icon.name: "dialog-warning"
            onClicked: root.open(skippedComp, "skippedfiles")
        }
    }

    FormCard.FormHeader { title: "Library maintenance" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: root.counts.total !== undefined ? root.counts.available + " of " + root.counts.total + " files available" : "Loading…"
            description: "Clean up stale data in your library database."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.deleted || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.deleted || 0) > 0
            text: root.n(root.counts.deleted, "Clean up 1 deleted file", "Clean up N deleted files")
            textItem.wrapMode: Text.Wrap
            description: "These files have been deleted via Roon, from the filesystem, or removed from a streaming service."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.unconfigured || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.unconfigured || 0) > 0
            text: root.n(root.counts.unconfigured, "Clean up 1 file that is not associated with a storage location", "Clean up N files that are not associated with a storage location")
            textItem.wrapMode: Text.Wrap
            description: "These files are unavailable because the storage location that they were associated with no longer exists."
        }
        FormCard.FormDelegateSeparator { visible: (root.counts.disabled || 0) > 0 }
        FormCard.FormTextDelegate {
            visible: (root.counts.disabled || 0) > 0
            text: "Clean up " + root.counts.disabled + " files that are associated with disabled storage locations"
            textItem.wrapMode: Text.Wrap
            description: "These files are unavailable because the storage location or account that they were associated with is disabled."
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Clean up library"
            icon.name: "edit-clear-all"
            enabled: root.junk > 0
            onClicked: cleanConfirm.open()
        }
    }

    // ---- audio analysis
    FormCard.FormHeader { title: root.scheduling ? "Background Audio Analysis" : "Background audio analysis speed"; visible: !!root.an.supported }
    FormCard.FormCard {
        visible: !!root.an.supported
        FormCard.FormSectionText {
            text: "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays."
        }
        // A Core that schedules background work: the mode (Scheduled or Unscheduled) and its dialog.
        FormCard.FormButtonDelegate {
            visible: root.scheduling
            text: root.an.speed === "Scheduled" ? "Scheduled" : "Unscheduled"
            description: root.an.speed === "Scheduled" ? (root.pausedUntil() || "Audio files are analyzed according to your background work schedule.")
                                                       : "Analysis can happen at any time, including during playback."
            icon.name: "chronometer"
            onClicked: modeDialog.openNow()
        }
        FormCard.FormComboBoxDelegate {
            id: speedBox
            visible: !root.scheduling
            text: "Background audio analysis speed"
            readonly property var list: root.speedChoices()
            model: list
            textRole: "text"
            currentIndex: root.speedIndex(list)
            Binding { target: speedBox; property: "currentIndex"; value: root.speedIndex(speedBox.list) }
            onActivated: index => root.chooseSpeed(list[index])
        }
        FormCard.FormTextDelegate {
            visible: !!root.progress
            text: "Analyzing: " + (root.progress ? root.progress.done : 0) + " / " + (root.progress ? root.progress.total : 0)
        }
        FormCard.FormDelegateSeparator { visible: !!root.an.onDemandSupported }
        FormCard.FormComboBoxDelegate {
            id: demandBox
            visible: !!root.an.onDemandSupported
            text: "On-demand audio analysis speed"
            description: "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand."
            model: root.onDemandChoices
            textRole: "text"
            currentIndex: Math.max(0, root.onDemandChoices.findIndex(c => c.value === root.an.onDemand))
            Binding { target: demandBox; property: "currentIndex"; value: Math.max(0, root.onDemandChoices.findIndex(c => c.value === root.an.onDemand)) }
            onActivated: index => root.chooseOnDemand(root.onDemandChoices[index])
        }
    }

    // ---- Background Work
    FormCard.FormCard {
        visible: !!root.an.supported && root.scheduling
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormButtonDelegate {
            text: "Background Work"
            description: "Schedule library metadata updates and system maintenance\n" + root.scheduleLine() + (root.scheduleOff ? "" : ".")
            descriptionItem.maximumLineCount: 3
            icon.name: "chronometer"
            onClicked: workDialog.openNow()
        }
        FormCard.FormTextDelegate {
            visible: root.stale
            text: "Background work hasn't run in 7+ days! Consider adjusting your schedule."
            textItem.color: Kirigami.Theme.negativeTextColor
            textItem.wrapMode: Text.Wrap
            icon.name: "dialog-warning"
        }
    }

    // ---- dialogs and pages
    Component { id: importComp; ImportSettingsPage {} }
    Component { id: unmergeArtistsComp; UnmergePage { kind: "artist" } }
    Component { id: unmergeWorksComp; UnmergePage { kind: "work" } }
    Component { id: genreComp; GenreMappingsPage {} }
    Component { id: skippedComp; SkippedFilesPage {} }

    AnalysisModeDialog {
        id: modeDialog
        choices: root.speedChoices()
        scheduleText: root.scheduleLine()
        onScheduleRequested: workDialog.openNow()
        onConfirmRequested: choice => { root.pendingKind = "speed"; root.pendingChoice = choice; confirm.open(); }
    }
    BackgroundWorkDialog { id: workDialog }

    Kirigami.PromptDialog {
        id: confirm
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        readonly property bool fast: !!root.pendingChoice && root.pendingChoice.speed === "Fast"
        title: root.pendingKind === "ondemand" ? "On-demand audio analysis" : "Background audio analysis"
        subtitle: root.pendingKind === "ondemand"
            ? "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working. Do you want to turn it off now?"
            : fast ? "Fast audio analysis requires substantial resources and may cause your PC's fan to run. Do you want to turn it on now?"
                   : "Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working. Do you want to turn it off now?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: confirm.close() },
            Kirigami.Action {
                text: "Yes"
                icon.name: "dialog-ok"
                onTriggered: {
                    if (root.pendingKind === "ondemand") Roon.muse("analysisSet", { onDemand: root.pendingChoice.value });
                    else root.applySpeed(root.pendingChoice);
                    confirm.close();
                }
            }
        ]
    }
    Kirigami.PromptDialog {
        id: cleanConfirm
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Clean up library"
        subtitle: "Remove " + root.junk + " stale files from your library database? This can't be undone."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: cleanConfirm.close() },
            Kirigami.Action { text: "Clean up library"; icon.name: "edit-clear-all"; onTriggered: { Roon.muse("libraryCleanUp", {}); cleanConfirm.close(); } }
        ]
    }
}
