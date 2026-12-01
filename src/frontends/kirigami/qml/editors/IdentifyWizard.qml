import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's metadata wizard (win_metadata_wizard, album Options > identify; ED-150). Phases follow the `identify` prop's mode:
//   autofind  the albums found by the files' track layout (identifyStart), "None of these look right" goes to the search,
//   search    Artist / Album / "Use file tag info" and the results (identifySearch, identifyUseFileTags),
//   reorder   the editions and the file to track rows (identifyChoose, identifyEdition, identifyMoveFile, identifyAddRow,
//             identifyEditRow), "Save" is identifySave.
// "Next" has no call of its own: it sends identifyChoose for the picked album. Back is identifyBack (Browser Back / Ctrl+Left).
IdentifyFrame {
    id: root
    maxUnits: 58
    readonly property var info: Roon.identify || ({})
    readonly property string mode: info.mode || "autofind"
    readonly property bool reorder: mode === "reorder"
    readonly property bool saving: !!info.saving
    readonly property bool canBack: reorder || (mode === "search" && !!info.hasAutoFind)
    property string albumOid: ""

    function openFor(oid) {
        albumOid = String(oid || "");
        find.picked = "";
        Roon.muse("identifyStart", { oid: albumOid });
        open();
    }
    function goBack() {
        if (canBack) {
            find.picked = "";
            Roon.muse("identifyBack");
        }
    }
    function next() {
        if (find.picked !== "") {
            Roon.muse("identifyChoose", { oid: find.picked });
            find.picked = "";
        }
    }

    // The window title is not named in Roon's outline; the menu entry is "Identify album".
    title: "Identify album"
    footerNote: root.saving ? "Saving changes." : ""
    primary: root.reorder ? saveAction : nextAction
    actions: [
        Kirigami.Action {
            text: "Back"
            icon.name: "go-previous"
            visible: root.canBack
            enabled: !root.saving
            onTriggered: root.goBack()
        },
        Kirigami.Action {
            text: "None of these look right"
            icon.name: "edit-find"
            visible: root.mode === "autofind" && (find.rows.length > 0 || !!root.info.error)
            onTriggered: Roon.muse("identifySearch", { album: root.info.albumHint || "", artist: root.info.artistHint || "" })
        },
        Kirigami.Action {
            id: nextAction
            text: "Next"
            icon.name: "go-next"
            visible: !root.reorder
            enabled: find.picked !== ""
            onTriggered: root.next()
        },
        Kirigami.Action {
            id: saveAction
            text: "Save"
            icon.name: "document-save"
            visible: root.reorder
            enabled: !root.saving && !!root.info.editions && root.info.editions.length > 0 && root.info.status !== "InProgress"
            onTriggered: Roon.muse("identifySave")
        }
    ]

    onClosed: Roon.muse("identifyClear")
    onInfoChanged: if (visible && info.saved) close()

    FileTagsDialog { id: tagsDlg }

    Shortcut {
        sequences: [StandardKey.Back, "Ctrl+Left"]
        enabled: root.visible && root.canBack && !root.saving
        onActivated: root.goBack()
    }

    Item {
        implicitWidth: root.preferredWidth
        implicitHeight: root.bodyHeight
        ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.gridUnit
            Layout.rightMargin: Kirigami.Units.gridUnit
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: !!root.info.album
            text: root.info.album ? (root.info.album.title || "") + (root.info.album.performedBy ? " · " + root.info.album.performedBy : "") : ""
            elide: Text.ElideRight
            color: Kirigami.Theme.disabledTextColor
        }
        IdentifyFindPhase {
            id: find
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Kirigami.Units.gridUnit
            Layout.rightMargin: Kirigami.Units.gridUnit
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: !root.reorder
            info: root.info
            narrow: root.narrow
        }
        IdentifyReorderPhase {
            onTagsRequested: (tags, title) => tagsDlg.openFor(tags, title)
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: Kirigami.Units.gridUnit
            Layout.rightMargin: Kirigami.Units.gridUnit
            visible: root.reorder
            info: root.info
            narrow: root.narrow
        }
    }
    }
}
