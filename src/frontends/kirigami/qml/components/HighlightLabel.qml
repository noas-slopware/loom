import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// A label whose text that matches a filter is drawn in the highlight colour (Roon's `color_filter_highlighted`, used by the
// nugs search tiles and the Live Radio section filter). An empty filter is plain text.
Controls.Label {
    id: root
    property string plain
    property string filter
    textFormat: Text.StyledText
    text: {
        const esc = s => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        const f = root.filter.trim();
        if (f === "")
            return esc(root.plain);
        const at = root.plain.toLowerCase().indexOf(f.toLowerCase());
        if (at < 0)
            return esc(root.plain);
        return esc(root.plain.substring(0, at)) + "<font color=\"" + Kirigami.Theme.highlightColor + "\"><b>" + esc(root.plain.substring(at, at + f.length)) + "</b></font>" + esc(root.plain.substring(at + f.length));
    }
}
