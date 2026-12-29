import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

Item {
    readonly property bool failed: !!win.pageEntry.args.failed
    LoadingState { visible: !parent.failed; anchors.centerIn: parent; width: Math.min(parent.width - (Style.spacingXL + Style.spacingS) * 2, 360); text: "Loading…" }
    EmptyState { visible: parent.failed; anchors.centerIn: parent; width: Math.min(parent.width - (Style.spacingXL + Style.spacingS) * 2, 360); icon: "error"; text: "Error loading saved page" }
}
