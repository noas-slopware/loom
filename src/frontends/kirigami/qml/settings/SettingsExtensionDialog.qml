import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_extension_settings`: the dialog an extension that supports settings gets. The title is the
// extension's name with its version in small text; the body is drawn from the extension's own layout (groups with a
// +/- toggle, zone pickers, dropdowns, integer and string fields, each with a red error line, plus labels). Items the
// extension marks `needs_feedback` ask it again on change. Save does a dry run first (extensionSettingsSave
// {values, dryRun: true}) and then the real one; Cancel closes (extensionSettingsClose).
SheetDialog {
    id: root
    // The extension row ({oid, name, version, settings: {loading, title, version, settings: {layout, values, has_error},
    // saving, result: {ok, dryRun, errors, message}}}) this dialog shows.
    property string extensionOid: ""
    readonly property var ext: (Roon.extensions || []).find(e => String(e.oid) === root.extensionOid) || ({})
    readonly property var exState: ext.settings || ({})
    readonly property var exBody: exState.settings || ({})
    readonly property var exLayout: exBody.layout || []
    readonly property var saveResult: exState.result || ({})
    // What the user typed, by setting key; starts as the extension's values.
    property var typed: ({})
    property bool dirtyFromUser: false
    property bool saveAfterDry: false
    readonly property bool isLoading: !!exState.loading && !exState.settings

    function openFor(oid) {
        root.extensionOid = String(oid);
        root.typed = ({});
        root.dirtyFromUser = false;
        root.saveAfterDry = false;
        Roon.muse("extensionSettingsOpen", { oid: String(oid) });
        open();
    }
    function setValue(key, v) {
        const c = Object.assign({}, root.typed);
        c[key] = v;
        root.typed = c;
        root.dirtyFromUser = true;
    }
    function valueOf(key) {
        if (root.typed[key] !== undefined)
            return root.typed[key];
        const v = exBody.values ? exBody.values[key] : undefined;
        return v;
    }
    function allValues() {
        // Plain JSON copies: the saved values come from the daemon as QVariant wrappers.
        const out = JSON.parse(JSON.stringify(exBody.values === undefined ? ({}) : exBody.values));
        for (const k in root.typed)
            out[k] = root.typed[k];
        return out;
    }
    function save() {
        root.saveAfterDry = true;
        Roon.muse("extensionSettingsSave", { values: root.allValues(), dryRun: true });
    }
    // The dry run's answer: no errors -> the real save, which closes the dialog when it works.
    onSaveResultChanged: {
        if (root.saveAfterDry && saveResult.dryRun) {
            root.saveAfterDry = false;
            if (saveResult.ok && !(saveResult.errors || []).length)
                Roon.muse("extensionSettingsSave", { values: root.allValues(), dryRun: false });
        }
    }
    onClosed: Roon.muse("extensionSettingsClose")

    title: exState.title || ext.name || "Extension settings"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.exState.saving ? "Saving" : "Save"
            icon.name: "document-save"
            enabled: !root.isLoading && !root.exState.saving
            onTriggered: root.save()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            // Always shown (empty when there is no version): a dialog whose only content starts hidden never sizes itself.
            text: (root.exState.version || root.ext.version) ? "Version " + (root.exState.version || root.ext.version) : " "
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.BusyIndicator { visible: root.isLoading; running: visible; Layout.alignment: Qt.AlignHCenter }
        Controls.Label {
            visible: !!root.exState.error
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: String(root.exState.error || "")
        }
        Repeater {
            model: root.exLayout
            delegate: SettingsExtensionItem {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 24
                spec: modelData
                dialog: root
            }
        }
        // The save's own answer (a dry run's field errors show under their fields).
        Controls.Label {
            visible: !!root.saveResult.message || ((root.saveResult.errors || []).length > 0 && !root.saveResult.ok)
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            color: root.saveResult.ok ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.negativeTextColor
            text: root.saveResult.message || (root.saveResult.errors || []).join("\n")
        }
    }
}
