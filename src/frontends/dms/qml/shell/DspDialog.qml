import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's MUSE (DSP) & Signal Path dialog (from the volume popup): shows the current zone's
// live Signal Path quality and stages, plus MUSE master enable, presets and per-filter switches.
Popup {
    id: root
    modal: true
    dim: true
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(540, parent ? parent.width - 48 : 540)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
    onAboutToShow: Roon.loadZoneDsp()

    readonly property var dsp: Roon.zoneDsp
    readonly property var sp: dsp.signalPath || ({})
    readonly property var steps: sp.steps || []
    readonly property var presets: dsp.presets || []
    readonly property var items: dsp.items || []

    contentItem: Column {
        spacing: Ui.spacingL
        Flickable {
            width: parent.width
            height: Math.min(col.implicitHeight, (root.parent ? root.parent.height - 140 : 620) - doneBtn.height - Ui.spacingL)
            contentHeight: col.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            SmoothWheel {}
            Column {
                id: col
                width: parent.width
                spacing: Ui.spacingL

            // Header + Signal Path quality badge
            Item {
                width: parent.width
                height: Math.max(titleCol.implicitHeight, qualBadge.height)
                Column {
                    id: titleCol
                    anchors.left: parent.left
                    anchors.right: qualBadge.visible ? qualBadge.left : parent.right
                    anchors.rightMargin: Ui.spacingM
                    StyledText { text: "MUSE · " + (Roon.currentZone.name || "Zone"); font.pixelSize: Ui.fontSizeXXLarge }
                    StyledText {
                        visible: !!root.sp.processingSpeed && root.sp.processingSpeed > 0
                        text: root.sp.processingSpeed ? ("Processing speed " + root.sp.processingSpeed.toFixed(1) + "×") : ""
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                    }
                }
                Rectangle {
                    id: qualBadge
                    visible: !!root.sp.quality
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: 28
                    width: qualLabel.implicitWidth + Ui.spacingM * 2
                    radius: height / 2
                    color: root.sp.quality === "Lossless" ? Theme.primaryContainer : Theme.secondaryContainer
                    StyledText {
                        id: qualLabel
                        anchors.centerIn: parent
                        text: root.sp.quality || ""
                        font.pixelSize: Ui.fontSizeSmall
                        font.weight: Ui.fontWeightMedium
                        color: root.sp.quality === "Lossless" ? Theme.onPrimaryContainer : Theme.onSecondaryContainer
                    }
                }
            }

            // Signal Path stages
            Column {
                visible: root.steps.length > 0
                width: parent.width
                spacing: 2
                StyledText {
                    text: "Signal path"
                    font.pixelSize: Ui.fontSizeSmall
                    font.weight: Ui.fontWeightMedium
                    color: Theme.primary
                    bottomPadding: Ui.spacingXS
                }
                Repeater {
                    model: root.steps
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: modelData.detail ? 72 : 56
                        first: index === 0
                        last: index === root.steps.length - 1
                        interactive: false
                        restColor: Theme.surfaceContainerLow
                        Rectangle {
                            id: dot
                            width: 10; height: 10; radius: 5
                            anchors.verticalCenter: parent.verticalCenter
                            color: modelData.quality === "Lossless" ? Theme.primary
                                 : modelData.quality === "Enhanced" ? Theme.tertiary : Theme.onSurfaceVariant
                        }
                        Column {
                            anchors.left: dot.right
                            anchors.leftMargin: Ui.spacingM
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.title; font.weight: Ui.fontWeightMedium }
                            StyledText { width: parent.width; visible: !!modelData.detail; text: modelData.detail || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                        }
                    }
                }
            }

            // MUSE master switch + Presets + Filters
            StyledText {
                visible: !!root.dsp.loading
                text: "Loading MUSE settings…"
                color: Theme.onSurfaceVariant
            }
            StyledText {
                visible: !root.dsp.loading && !root.dsp.supported && root.steps.length === 0
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.onSurfaceVariant
                text: "No active audio device DSP configuration for this zone."
            }
            ListRow {
                visible: !!root.dsp.supported && !root.dsp.loading
                width: parent.width
                height: 72
                first: true
                last: true
                restColor: Theme.surfaceContainerLow
                onClicked: Roon.setDspEnabled(!root.dsp.enabled)
                Column {
                    anchors.left: parent.left
                    anchors.right: masterSw.left
                    anchors.rightMargin: Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { text: "Enable MUSE"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        visible: !!root.dsp.activePreset
                        text: "Preset: " + (root.dsp.activePreset || "")
                        font.pixelSize: Ui.fontSizeSmall
                        color: Theme.onSurfaceVariant
                    }
                }
                DToggle {
                    id: masterSw
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: !!root.dsp.enabled
                    onToggled: on => Roon.setDspEnabled(on)
                }
            }
            Column {
                visible: !!root.dsp.supported && !root.dsp.loading && root.presets.length > 0
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Presets"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingXS
                    Repeater {
                        model: root.presets
                        delegate: DChip {
                            required property var modelData
                            text: modelData.name
                            selected: modelData.name === root.dsp.activePreset
                            onClicked: Roon.loadDspPreset(modelData.oid)
                        }
                    }
                }
            }
            Column {
                visible: !!root.dsp.supported && !root.dsp.loading && root.items.length > 0
                width: parent.width
                spacing: 2
                StyledText { text: "Filters"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary; bottomPadding: Ui.spacingXS }
                Repeater {
                    model: root.items
                    delegate: ListRow {
                        id: fi
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: 56
                        first: index === 0
                        last: index === root.items.length - 1
                        restColor: Theme.surfaceContainerLow
                        interactive: !!modelData.canToggle
                        onClicked: if (modelData.canToggle) Roon.setDspItemEnabled(modelData.oid, !modelData.enabled)
                        StyledText {
                            anchors.left: parent.left
                            anchors.right: fiSw.left
                            anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            text: fi.modelData.name
                            font.pixelSize: Ui.fontSizeLarge
                            opacity: fi.modelData.enabled ? 1 : 0.55
                        }
                        DToggle {
                            id: fiSw
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: !!fi.modelData.canToggle
                            checked: !!fi.modelData.enabled
                            onToggled: on => Roon.setDspItemEnabled(fi.modelData.oid, on)
                        }
                    }
                }
            }
            }
        }
        DButton { id: doneBtn; anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: root.close() }
    }
}
