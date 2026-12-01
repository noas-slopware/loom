import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

// Kirigami.Dialog that becomes a bottom sheet on phone widths (the window under 600 px, the same
// line the shell uses for "compact"): full width, docked to the bottom edge, at most 85 % of the
// window high. On a wide window nothing here applies: it is the plain centred dialog.
Kirigami.Dialog {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool sheet: overlay !== null && overlay.width < 600

    Binding { target: root; property: "maximumHeight"; value: root.overlay ? root.overlay.height * 0.85 : 600; when: root.sheet; restoreMode: Binding.RestoreBinding }
    Binding { target: root; property: "width"; value: root.overlay ? root.overlay.width : 0; when: root.sheet; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root; property: "height"; value: root.overlay ? Math.min(root.implicitHeight, root.overlay.height * 0.85) : root.implicitHeight; when: root.sheet; restoreMode: Binding.RestoreBindingOrValue }
    Binding { target: root; property: "x"; value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, 0).x : 0; when: root.sheet; restoreMode: Binding.RestoreBinding }
    Binding {
        target: root; property: "y"; when: root.sheet; restoreMode: Binding.RestoreBinding
        value: root.parent && root.overlay ? root.parent.mapFromItem(root.overlay, 0, root.overlay.height - root.height).y : 0
    }
}
