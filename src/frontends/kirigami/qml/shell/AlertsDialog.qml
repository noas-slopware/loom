import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's alerts list (the top bar's warning triangle): background work (importing, rescanning,
// improving metadata, backups, stale work, offline storage). Roon.alerts = { items:[{ id, kind,
// severity info|warning|error|progress, title, text, detail, progress {done,total}, complete,
// action {label, target | url} }], count (rows that need attention), total }. An action opens a
// Settings page or a web link; the stale-work notice also has Roon's "Remind me later".
// Built when first opened (Main's Loader) so the closed window carries none of it.
Kirigami.Dialog {
    id: dlg
    readonly property var al: Roon.alerts || ({})
    readonly property var items: al.items || []
    title: "Alerts"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: dlg.close() } ]

    function iconFor(sev) {
        return sev === "error" ? "dialog-error" : sev === "warning" ? "dialog-warning" : sev === "progress" ? "view-refresh" : "dialog-information";
    }
    function colorFor(sev) {
        return sev === "error" ? Kirigami.Theme.negativeTextColor : sev === "warning" ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor;
    }
    function act(a) {
        if (!a)
            return;
        dlg.close();
        if (a.url)
            Qt.openUrlExternally(a.url);
        else if (a.target && a.target.indexOf("settings") === 0)
            root.openSettingsTarget(a.target);
    }

    ColumnLayout {
        spacing: 0
        Kirigami.PlaceholderMessage {
            visible: dlg.items.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit
            text: "No alerts."
            icon.name: "dialog-ok"
        }
        Repeater {
            model: dlg.items
            delegate: ColumnLayout {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Separator { Layout.fillWidth: true; visible: row.index > 0 }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        source: row.modelData.complete ? "dialog-ok" : dlg.iconFor(row.modelData.severity)
                        color: dlg.colorFor(row.modelData.severity)
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.modelData.title || ""
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.text
                            text: row.modelData.text || ""
                            wrapMode: Text.Wrap
                        }
                        Controls.ProgressBar {
                            Layout.fillWidth: true
                            visible: !!row.modelData.progress && !row.modelData.complete && row.modelData.progress.total > 0
                            from: 0
                            to: row.modelData.progress ? Math.max(1, row.modelData.progress.total) : 1
                            value: row.modelData.progress ? row.modelData.progress.done : 0
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.modelData.detail
                            text: row.modelData.detail || ""
                            wrapMode: Text.Wrap
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                        RowLayout {
                            visible: !!row.modelData.action || row.modelData.kind === "bgworkStale"
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Button {
                                visible: !!row.modelData.action
                                text: row.modelData.action ? row.modelData.action.label : ""
                                onClicked: dlg.act(row.modelData.action)
                            }
                            Controls.Button {
                                visible: row.modelData.kind === "bgworkStale"
                                text: "Remind me later"
                                flat: true
                                onClicked: Roon.snoozeBackgroundAlert()
                            }
                        }
                    }
                }
            }
        }
    }
}
