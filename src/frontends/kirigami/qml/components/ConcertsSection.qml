import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Upcoming Concerts" on an artist page (artistExtras.concerts): the featured ones first, then the
// rest; a row opens the concert's page in the browser.
ColumnLayout {
    id: root
    readonly property var cc: (Roon.artistExtras && Roon.artistExtras.concerts) || ({})
    readonly property var rows: {
        const feat = cc.featured || [], all = cc.all || [], seen = {}, out = [];
        for (const c of feat.concat(all)) {
            if (seen[c.id]) continue;
            seen[c.id] = true;
            out.push(c);
        }
        return out;
    }
    spacing: Kirigami.Units.smallSpacing
    function dateText(c) {
        if (!c.date) return "";
        const d = new Date(c.date);
        if (isNaN(d.getTime())) return String(c.date);
        let t = d.toLocaleDateString(Qt.locale(), Locale.LongFormat);
        if (c.endDate) { const e = new Date(c.endDate); if (!isNaN(e.getTime()) && e.toDateString() !== d.toDateString()) t += " to " + e.toLocaleDateString(Qt.locale(), Locale.ShortFormat); }
        return t;
    }

    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Upcoming Concerts" }
    Controls.BusyIndicator { visible: !!root.cc.loading; running: visible }
    Controls.Label {
        visible: !root.cc.loading && root.rows.length === 0
        text: "No upcoming concerts"
        color: Kirigami.Theme.disabledTextColor
    }
    Repeater {
        model: root.rows
        delegate: Controls.ItemDelegate {
            id: ev
            required property var modelData
            Layout.fillWidth: true
            enabled: !!modelData.url
            onClicked: Qt.openUrlExternally(modelData.url)
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    source: "view-calendar-event"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (ev.modelData.name || "") + (ev.modelData.canceled ? " (canceled)" : "")
                        elide: Text.ElideRight
                        font.strikeout: !!ev.modelData.canceled
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [root.dateText(ev.modelData), ev.modelData.venue, ev.modelData.location].filter(x => !!x).join(" · ")
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                Controls.Label {
                    visible: ev.modelData.distance !== undefined && ev.modelData.distance !== null && ev.modelData.distance !== ""
                    text: String(ev.modelData.distance)
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }
    }
}
