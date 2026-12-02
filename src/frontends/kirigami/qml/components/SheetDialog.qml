import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

// Kirigami.Dialog that becomes a bottom sheet on phone widths (the window under 600 px, the same
// line the shell uses for "compact"): full width, docked to the bottom edge, at most 85 % of the
// window high. On a wide window it is the plain centred dialog, capped at 90 % of the window high.
Kirigami.Dialog {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool sheet: overlay !== null && overlay.width < 600
    // Content made of FormCard delegates (the dialog's padding 0) starts its text at FormCard's horizontal padding
    // (largeSpacing + smallSpacing): the header's title and close button move to that edge, as in Kirigami Addons'
    // FormCardDialog, so the title lines up with the rows under it.
    property bool formContent: false
    Binding { target: root.header; property: "leftPadding"; value: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing; when: root.formContent && root.header !== null; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root.header; property: "rightPadding"; value: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing; when: root.formContent && root.header !== null; restoreMode: Binding.RestoreBindingOrValue }

    Binding { target: root; property: "maximumHeight"; value: root.overlay ? root.overlay.height * 0.85 : 600; when: root.sheet; restoreMode: Binding.RestoreBinding }
    // A wide window: the content scrolls inside the window; without a cap a long dialog's footer ran past the bottom edge.
    Binding { target: root; property: "maximumHeight"; value: root.overlay ? Math.round(root.overlay.height * 0.9) : 700; when: !root.sheet; restoreMode: Binding.RestoreBinding }
    Binding { target: root; property: "width"; value: root.overlay ? root.overlay.width : 0; when: root.sheet; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root; property: "x"; value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, 0).x : 0; when: root.sheet; restoreMode: Binding.RestoreBinding }
    Binding {
        target: root; property: "y"; when: root.sheet; restoreMode: Binding.RestoreBinding
        value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, root.overlay.height - root.height).y : 0
    }

    // A sheet is as high as its content, up to 85 % of the window; set by hand because the content (wrapping text,
    // Flows) settles after the first layout. A wide window gets the plain implicit height.
    function fit() { height = sheet && overlay ? Math.min(implicitHeight, overlay.height * 0.85) : implicitHeight; }
    onImplicitHeightChanged: fit()
    onAboutToShow: fit()
    onSheetChanged: fit()
}
