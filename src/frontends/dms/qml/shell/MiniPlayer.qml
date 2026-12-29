pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import QtCore
import Quickshell.Widgets
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The mini player: a small window of its own with the cover, lyrics or the queue over it, and the player's controls. The
// main window is hidden while it shows (Main). From dux-music (MIT): Modules/MiniWindow.qml, MiniPanel.qml.
Window {
    id: root
    property var bar
    property var shell                      // ShellA: volume keys
    property string panel: ""               // "" | "lyrics" | "queue"
    signal mainRequested
    signal quitRequested
    readonly property bool hasTrack: !!bar.np.title
    // On its own, or it would hide with the main window.
    transientParent: null
    title: "Mini player"
    color: Ui.paneSurface
    minimumWidth: 340
    minimumHeight: 536
    width: Math.max(minimumWidth, store.width)
    height: Math.max(minimumHeight, store.height)
    Settings { id: store; category: "miniPlayer"; property int width: 360; property int height: 576 }
    onClosing: { keepSize(); quitRequested(); }
    // A tile the compositor hands out isn't a size to come back to.
    function keepSize() {
        if (visibility !== Window.Windowed || width > Screen.width / 2 || height > Screen.height * 0.9) return;
        store.width = width;
        store.height = height;
    }
    Component.onDestruction: keepSize()
    function togglePanel(view) { panel = panel === view ? "" : view; }

    Shortcut { sequence: "Ctrl+Shift+M"; onActivated: root.mainRequested() }
    Shortcut { sequence: "Space"; enabled: !root.activeFocusItem || !root.activeFocusItem.activeFocusOnTab; onActivated: Roon.playPause() }
    Shortcut { sequences: ["Ctrl+J", "Media Previous"]; onActivated: Roon.previous() }
    Shortcut { sequences: ["Ctrl+K", "Media Next"]; onActivated: Roon.next() }
    Shortcut { sequences: ["Ctrl+T", "Media Stop"]; onActivated: Roon.stop() }
    Shortcut { sequences: ["Media Play", "Toggle Media Play/Pause", "Media Pause"]; onActivated: Roon.playPause() }
    Shortcut { sequences: ["Ctrl+Up", "Volume Up"]; onActivated: root.shell.stepVolume(1, false) }
    Shortcut { sequences: ["Ctrl+Down", "Volume Down"]; onActivated: root.shell.stepVolume(-1, false) }
    Shortcut { sequences: ["Ctrl+M", "Volume Mute"]; onActivated: root.shell.muteAll() }
    Shortcut { sequence: "Ctrl+E"; onActivated: root.togglePanel("queue") }
    Shortcut { sequence: "Esc"; enabled: root.panel !== ""; onActivated: root.panel = "" }

    component Control: LoomIconButton {
        property bool on: false
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        buttonSize: Style.buttonHeightS
        variant: on ? "tonal" : "standard"
        iconFilled: on
        iconColor: on ? Style.onSecondaryContainer : Style.onSurfaceVariant
    }

    // Any part that takes no click moves the window.
    MouseArea { anchors.fill: parent; onPressed: root.startSystemMove() }
    HoverHandler { id: hover }

    ClippingRectangle {
        id: stage
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: below.top
        anchors.margins: Style.spacingL
        anchors.bottomMargin: Style.spacingM
        radius: Style.cornerRadiusL
        color: Style.surfaceContainerHigh
        CoverArt { id: art; anchors.fill: parent; radius: 0; imageKey: root.bar.np.image || ""; requestSize: 800; placeholderIcon: "music_note" }

        FocusScope {
            id: over
            anchors.fill: parent
            property string shownView: ""
            property real reveal: root.panel !== "" ? 1 : 0
            readonly property string view: root.panel
            onViewChanged: if (view !== "") shownView = view
            Component.onCompleted: shownView = view
            Behavior on reveal { enabled: !Style.reduceMotion; NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
            visible: reveal > 0
            enabled: root.panel !== ""
            opacity: reveal
            MultiEffect { anchors.fill: parent; source: art; autoPaddingEnabled: false; blurEnabled: true; blur: 1; blurMax: 48 }
            Rectangle { anchors.fill: parent; color: Style.withAlpha(Style.surfaceContainer, 0.86) }
            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true }
            Item {
                width: parent.width
                height: parent.height
                y: (1 - over.reveal) * Style.spacingXL
                LineText { id: heading; width: parent.width; height: Style.buttonHeightS + Style.spacingS * 2; text: over.shownView === "queue" ? "Queue" : "Lyrics"; font.weight: Style.fontWeightMedium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                Loader {
                    anchors.fill: parent
                    anchors.topMargin: heading.height
                    active: over.visible
                    sourceComponent: over.shownView === "queue" ? queueView : lyricsView
                }
            }
        }
        // Back to the main window, and close: shown with the pointer in the window, and over a panel.
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Style.spacingS
            height: Style.buttonHeightS
            opacity: hover.hovered || root.panel !== "" || mainButton.activeFocus || closeButton.activeFocus ? 1 : 0
            Behavior on opacity { enabled: !Style.reduceMotion; NumberAnimation { duration: Style.expressiveDurations.expressiveFastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveFastEffects } }
            LoomIconButton { id: mainButton; anchors.left: parent.left; buttonSize: Style.buttonHeightS; variant: "tonal"; iconName: "open_in_full"; tooltipText: "Main window (Ctrl+Shift+M)"; onClicked: root.mainRequested() }
            LoomIconButton { id: closeButton; anchors.right: parent.right; buttonSize: Style.buttonHeightS; variant: "tonal"; iconName: "close"; tooltipText: "Close"; onClicked: root.close() }
        }
    }
    Component { id: queueView; Item { MiniQueue { anchors.fill: parent; anchors.leftMargin: Style.spacingS; anchors.rightMargin: Style.spacingS } } }
    Component {
        id: lyricsView
        Item {
            LyricsView { anchors.fill: parent; anchors.bottomMargin: Style.spacingS; anchors.leftMargin: Style.spacingM; anchors.rightMargin: Style.spacingM; visible: !!Roon.lyrics.available; fontSize: Style.fontSizeLarge; centred: true }
            LineText { anchors.centerIn: parent; visible: !Roon.lyrics.available; text: "No lyrics"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge }
        }
    }

    Column {
        id: below
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Style.spacingL
        spacing: Style.spacingS
        Column {
            width: parent.width
            TextSlide { width: parent.width; text: root.bar.np.title || "Nothing playing"; direction: root.bar.slide; horizontalAlignment: Text.AlignHCenter; color: Style.surfaceText; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            TextSlide { width: parent.width; text: root.bar.np.artist || " "; direction: root.bar.slide; horizontalAlignment: Text.AlignHCenter; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeMedium }
        }
        Item {
            width: parent.width
            height: seek.height
            LineText { id: elapsed; anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: Ui.formatTime(root.hasTrack ? Roon.position : 0); font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            DSeekbar {
                id: seek
                anchors.left: elapsed.right
                anchors.right: total.left
                anchors.leftMargin: Style.spacingM
                anchors.rightMargin: Style.spacingM
                length: root.bar.np.length || 0
                position: Roon.position
                playing: root.bar.playing
                shown: root.visible
                waveform: Roon.waveform
                onSeekRequested: s => Roon.seek(s)
            }
            LineText { id: total; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: Ui.formatTime(root.bar.np.length || 0); font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
        }
        // Five places, four small ones and play, spread over the width.
        Row {
            id: transport
            readonly property real gap: (width - Style.buttonHeightS * 4 - play.width) / 4
            width: parent.width
            height: Style.buttonHeightM
            spacing: gap
            Control { on: root.panel === "lyrics"; iconName: "lyrics"; tooltipText: "Lyrics"; onClicked: root.togglePanel("lyrics") }
            Control { iconName: "skip_previous"; iconFilled: true; iconColor: Style.surfaceText; tooltipText: "Previous"; enabled: root.bar.zone.canPrevious !== false; onClicked: root.bar.previous() }
            PlayButton { id: play; bar: root.bar; width: 80; height: Style.buttonHeightM }
            Control { iconName: root.bar.skipOnly ? "fast_forward" : "skip_next"; iconFilled: true; iconColor: Style.surfaceText; tooltipText: root.bar.skipOnly ? "Skip" : "Next"; enabled: root.bar.zone.canNext !== false || !!root.bar.zone.canSkip; onClicked: root.bar.next() }
            Control { on: root.panel === "queue"; iconName: "queue_music"; tooltipText: "Queue (Ctrl+E)"; onClicked: root.togglePanel("queue") }
        }
        // Under previous, play and next.
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Style.buttonHeightS
            spacing: transport.gap
            Control { on: !!root.bar.zone.shuffle; enabled: root.bar.trackMode && root.hasTrack; iconName: "shuffle"; tooltipText: "Shuffle"; onClicked: Roon.setShuffle(!root.bar.zone.shuffle) }
            Item { width: play.width; height: parent.height; TrackHeart { anchors.centerIn: parent; buttonSize: Style.buttonHeightS } }
            Control { enabled: !!Roon.nowPlayingInfo.oid; iconName: "playlist_add"; tooltipText: "Add to playlist"; onClicked: { picker.active = true; picker.item.openFor("track", Roon.nowPlayingInfo.oid, {}, true); } }
        }
    }
    Loader { id: picker; active: false; sourceComponent: PlaylistPicker { parent: Overlay.overlay } }
}
