import QtQuick
import Loom
import qs.DCommon.Common

// The text under a section title or between settings rows.
LineText {
    width: parent ? parent.width : 0
    rightPadding: Style.spacingS
    bottomPadding: Style.spacingS
    color: Style.onSurfaceVariant
    wrapMode: Text.WordWrap
    elide: Text.ElideNone
}
