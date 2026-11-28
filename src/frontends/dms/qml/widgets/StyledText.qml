import QtQuick
import Loom

// Single-line plain text sits on the primary font's metrics whatever script it holds.
// Qt sizes a line by the tallest font used in it, so a CJK fallback (Noto Sans CJK here)
// made a line 4 px taller with its baseline 3 px lower than a Latin one, and sibling
// cells, rows and columns drifted apart. A fixed line height from the primary font keeps
// every line the same height, and a paint-only shift puts the first baseline at the
// primary font's ascent (the shift never feeds back into layout, so no binding loop).
// Wrapped and rich text keep Qt's own line metrics.
Text {
    id: root
    readonly property bool _lock: wrapMode === Text.NoWrap && textFormat === Text.PlainText

    color: Theme.onSurface
    font.family: Theme.fontFamily
    font.pixelSize: Ui.fontSizeMedium
    font.weight: Theme.fontWeight
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    textFormat: Text.PlainText
    renderType: Text.NativeRendering
    lineHeightMode: _lock ? Text.FixedHeight : Text.ProportionalHeight
    lineHeight: _lock ? Math.ceil(_metrics.height) : 1.0

    FontMetrics { id: _metrics; font: root.font }
    // Where the content box starts inside the item (Text's own vertical alignment).
    readonly property real _alignOffset: {
        const free = height - topPadding - bottomPadding - contentHeight;
        return verticalAlignment === Text.AlignBottom ? free : verticalAlignment === Text.AlignVCenter ? free / 2 : 0;
    }
    transform: Translate {
        y: root._lock && root.text !== "" ? Math.round(_metrics.ascent - (root.baselineOffset - root.topPadding - root._alignOffset)) : 0
    }
}
