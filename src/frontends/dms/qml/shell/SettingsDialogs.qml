import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Settings > General modal dialogs (survey [N8]): Customize album display,
// Languages for artist and album names, Editorial sources, and Listen Later played
// thresholds. Each saves immediately on change and closes on Done / Escape / outside click.
Item {
    id: root

    // Each dialog is made the first time it opens and kept after: Settings opens without building ten dialogs.
    function dialog(loader) {
        loader.active = true;
        return loader.item;
    }
    function open(which) {
        if (which === "albumDisplay") dialog(albumDisplayDialogLoader).open();
        else if (which === "languages") dialog(languagesDialogLoader).open();
        else if (which === "editorial") dialog(editorialDialogLoader).open();
        else if (which === "listenLater") dialog(listenLaterDialogLoader).open();
        else if (which === "authorizations") dialog(authorizationsDialogLoader).open();
        else if (which === "manualCore") {
            const d = dialog(manualCoreDialogLoader);
            d.input.text = Roon.manualCoreHost;
            d.open();
        }
        else if (which === "raatName") {
            const d = dialog(raatNameDialogLoader);
            d.input.text = (Roon.raatEndpoint && Roon.raatEndpoint.name) || "";
            d.open();
        }
        else if (which === "raatflector") {
            const d = dialog(raatflectorDialogLoader);
            d.serverInput.text = (Roon.raatEndpoint && Roon.raatEndpoint.raatflectorServer) || "";
            d.tokenInput.text = (Roon.raatEndpoint && Roon.raatEndpoint.raatflectorToken) || "";
            d.open();
        }
        else if (which === "createProfile") dialog(profileDlgLoader).openCreate();
        else if (which === "editProfile") dialog(profileDlgLoader).openEdit((Roon.profiles || [])[0]);
    }
    function editProfile(profile) { dialog(profileDlgLoader).openEdit(profile); }
    function renameZone(zoneOid, currentName) {
        renameZoneOid = String(zoneOid || "");
        const d = dialog(renameZoneDialogLoader);
        d.input.text = String(currentName || "");
        d.open();
    }
    property string profileEditOid: ""
    property string renameZoneOid: ""

    // --- Customize album display (live preview tile + switches) -------------------------
    Loader {
        id: albumDisplayDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: albumDisplayDialog
            dialogWidth: 680
            readonly property string previewDetail: {
                const p = [];
                if (Roon.prefs.albumFormat) p.push("FLAC 48/24");
                if (Roon.prefs.albumLoudness) p.push("∫ 6");
                return p.join(" | ");
            }
            heading: "Customize album display"
            bodySpacing: Style.spacingL
            Flow {
                id: optsRow
                width: parent.width
                spacing: Style.spacingXL
                // Live preview tile, mirroring Roon's left preview panel.
                Rectangle {
                    width: 208
                    height: previewCell.implicitHeight + Style.spacingL * 2
                    radius: Style.cornerRadiusXL   // M3E optical nested roundness: 28 - 16 padding = 12 (CoverArt m)
                    color: Style.hostChipSurface
                    // top-aligned with the switches (centred, it sat half a dialog down beside a scrolling list)
                    AlbumCell {
                        id: previewCell
                        x: Style.spacingL
                        y: Style.spacingL
                        width: 208 - Style.spacingL * 2
                        title: "Album name"
                        subtitle: "Artist name"
                        detail: albumDisplayDialog.previewDetail
                        compilation: true
                        explicitContent: true
                        tidal: true
                        inLibrary: true
                        isPick: true
                        rating: 7
                    }
                }
                Column {
                    width: Ui.compact ? parent.width : parent.width - 208 - Style.spacingXL
                    spacing: 2
                    Repeater {
                        id: displayOpts
                        model: [
                            { key: "albumFormat", label: "Show album format", on: !!Roon.prefs.albumFormat },
                            { key: "albumLoudness", label: "Show album dynamic range", on: !!Roon.prefs.albumLoudness },
                            { key: "albumCompilation", label: "Show compilation badge", on: !!Roon.prefs.albumCompilation },
                            { key: "albumExplicit", label: "Show explicit badge", on: Roon.prefs.albumExplicit !== false },
                            { key: "albumTidal", label: "Show TIDAL badge", on: Roon.prefs.albumTidal !== false },
                            { key: "albumInLibrary", label: "Show \"in library\" badge", on: Roon.prefs.albumInLibrary !== false },
                            { key: "albumPick", label: "Show album pick badge", on: !!Roon.prefs.albumPick },
                            { key: "albumRating", label: "Show album rating", on: !!Roon.prefs.albumRating },
                            { key: "albumListenLater", label: "Show album listen later badge", on: Roon.prefs.albumListenLater !== false, needs: "supportsListenLater" },
                            { key: "albumFavorite", label: "Show album favorite badge", on: Roon.prefs.albumFavorite !== false },
                            { key: "albumBanned", label: "Show album banned badge", on: Roon.prefs.albumBanned !== false, needs: "supportsGlobalBans" },
                            { key: "albumQobuz", label: "Show Qobuz badge", on: Roon.prefs.albumQobuz !== false },
                            { key: "albumKkbox", label: "Show KKBOX badge", on: Roon.prefs.albumKkbox !== false, kkbox: true },
                            { key: "albumNugs", label: "Show nugs badge", on: Roon.prefs.albumNugs !== false },
                            { key: "albumMqa", label: "Show MQA badge", on: !!Roon.prefs.albumMqa },
                            { key: "albumLive", label: "Show live badge", on: !!Roon.prefs.albumLive },
                            { key: "albumBootleg", label: "Show bootleg badge", on: !!Roon.prefs.albumBootleg },
                            { key: "albumVersion", label: "Show album version", on: !!Roon.prefs.albumVersion }
                        // Roon lists the KKBOX badge only while KKBOX is signed in.
                        ].filter(o => (!o.kkbox || (Roon.serviceLogins || []).some(s => s.id === "kkbox" && s.signedIn)) && (!o.needs || (Roon.libraryStatus || {})[o.needs] !== false))
                        delegate: ListRow {
                            id: optRow
                            required property var modelData
                            required property int index
                            width: parent.width
                            height: 56
                            first: index === 0
                            last: index === displayOpts.count - 1
                            onClicked: Roon.setPref(optRow.modelData.key, !optRow.modelData.on)
                            LineText {
                                anchors.left: parent.left
                                anchors.right: optSw.left
                                anchors.rightMargin: Style.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                text: optRow.modelData.label
                                font.pixelSize: Style.fontSizeLarge
                            }
                            DToggle {
                                id: optSw
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                checked: optRow.modelData.on
                                onToggled: on => Roon.setPref(optRow.modelData.key, on)
                            }
                        }
                    }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Done"; onClicked: albumDisplayDialog.close() }
            ]
        }
    }

    // --- Languages for artist and album names ------------------------------------------
    Loader {
        id: languagesDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: languagesDialog
            dialogWidth: 540
            function enabledCount(list) {
                let n = 0;
                for (let i = 0; i < list.length; i++) if (list[i].enabled) n++;
                return n;
            }
            function normalize(list) {
                const on = [], off = [];
                for (let i = 0; i < list.length; i++) {
                    if (list[i].enabled) on.push(list[i]);
                    else off.push(list[i]);
                }
                off.sort((a, b) => String(a.native || a.tag || "").localeCompare(String(b.native || b.tag || "")));
                return on.concat(off);
            }
            function commit(list) {
                const y = langList.contentY;
                Roon.nameLanguages = normalize(list);
                Qt.callLater(() => {
                    langList.contentY = Math.min(y, Math.max(0, langList.contentHeight - langList.height));
                });
            }
            heading: "Languages for artist and album names"
            bodySpacing: Style.spacingM
            LineText {
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Style.onSurfaceVariant
                text: "Loom will display artist and album names in the languages you can read. Order the list below to reflect which languages you're most comfortable with."
            }
            DListView {
                id: langList
                width: parent.width
                height: Math.min(440, contentHeight)
                clip: true
                spacing: 2
                model: languagesDialog.normalize(Roon.nameLanguages || [])
                delegate: ListRow {
                    id: lr
                    required property var modelData
                    required property int index
                    readonly property int onCount: languagesDialog.enabledCount(Roon.nameLanguages || [])
                    readonly property bool locked: !!modelData.enabled && onCount <= 1
                    width: langList.width
                    height: 56
                    first: index === 0
                    last: index === langList.count - 1
                    interactive: !locked
                    onClicked: if (!locked) flip(!modelData.enabled)
                    function move(delta) {
                        const l = languagesDialog.normalize(Roon.nameLanguages || []).slice();
                        const target = index + delta;
                        if (target < 0 || target >= onCount) return;
                        const [it] = l.splice(index, 1);
                        l.splice(target, 0, it);
                        languagesDialog.commit(l);
                    }
                    function flip(on) {
                        const l = languagesDialog.normalize(Roon.nameLanguages || []).slice();
                        const [it] = l.splice(index, 1);
                        l.push(Object.assign({}, it, { enabled: on }));
                        languagesDialog.commit(l);
                    }
                    LineText {
                        anchors.left: parent.left
                        anchors.right: langCtrl.left
                        anchors.rightMargin: Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        text: lr.modelData.native || lr.modelData.tag
                        font.pixelSize: Style.fontSizeLarge
                        opacity: lr.modelData.enabled ? 1 : 0.55
                    }
                    Row {
                        id: langCtrl
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.spacingXS
                        LoomIconButton { visible: !!lr.modelData.enabled; iconName: "arrow_upward"; enabled: lr.index > 0; tooltipText: "Move up"; onClicked: lr.move(-1) }
                        LoomIconButton { visible: !!lr.modelData.enabled; iconName: "arrow_downward"; enabled: lr.index < lr.onCount - 1; tooltipText: "Move down"; onClicked: lr.move(1) }
                        DToggle {
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: !lr.locked
                            opacity: lr.locked ? 0.5 : 1
                            checked: !!lr.modelData.enabled
                            onToggled: on => lr.flip(on)
                        }
                    }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Done"; onClicked: languagesDialog.close() }
            ]
        }
    }

    // --- Editorial sources --------------------------------------------------------------
    Loader {
        id: editorialDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: editorialDialog
            dialogWidth: 560
            function enabledCount(list) {
                let n = 0;
                for (let i = 0; i < list.length; i++) if (list[i].enabled) n++;
                return n;
            }
            function normalize(list) {
                const on = [], off = [];
                for (let i = 0; i < list.length; i++) {
                    if (list[i].enabled) on.push(list[i]);
                    else off.push(list[i]);
                }
                off.sort((a, b) => String(a.name || a.source || "").localeCompare(String(b.name || b.source || "")));
                return on.concat(off);
            }
            function commit(list) {
                const y = edList.contentY;
                Roon.editorialList = normalize(list);
                Qt.callLater(() => {
                    edList.contentY = Math.min(y, Math.max(0, edList.contentHeight - edList.height));
                });
            }
            heading: "Editorial sources"
            bodySpacing: Style.spacingM
            LineText {
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Style.onSurfaceVariant
                text: "Loom can display long form text like album descriptions and artist biographies from multiple sources."
            }
            DListView {
                id: edList
                width: parent.width
                height: Math.min(440, contentHeight)
                clip: true
                spacing: 2
                model: editorialDialog.normalize(Roon.editorialList || [])
                delegate: ListRow {
                    id: er
                    required property var modelData
                    required property int index
                    readonly property int onCount: editorialDialog.enabledCount(Roon.editorialList || [])
                    width: edList.width
                    height: 72
                    first: index === 0
                    last: index === edList.count - 1
                    onClicked: flip(!modelData.enabled)
                    function move(delta) {
                        const l = editorialDialog.normalize(Roon.editorialList || []).slice();
                        const target = index + delta;
                        if (target < 0 || target >= onCount) return;
                        const [it] = l.splice(index, 1);
                        l.splice(target, 0, it);
                        editorialDialog.commit(l);
                    }
                    function flip(on) {
                        const l = editorialDialog.normalize(Roon.editorialList || []).slice();
                        const [it] = l.splice(index, 1);
                        l.push(Object.assign({}, it, { enabled: on }));
                        editorialDialog.commit(l);
                    }
                    readonly property string langCode: {
                        const s = er.modelData.source || "";
                        const c = s.indexOf(":");
                        return c >= 0 ? s.slice(c + 1) : "";
                    }
                    Column {
                        anchors.left: parent.left
                        anchors.right: edCtrl.left
                        anchors.rightMargin: Style.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        opacity: er.modelData.enabled ? 1 : 0.55
                        LineText {
                            visible: er.langCode !== ""
                            text: er.langCode.toUpperCase()
                            font.pixelSize: Style.fontSizeSmall
                            color: Style.onSurfaceVariant
                        }
                        LineText {
                            width: parent.width
                            text: er.modelData.name || er.modelData.source
                            font.pixelSize: Style.fontSizeLarge
                        }
                    }
                    Row {
                        id: edCtrl
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.spacingXS
                        LoomIconButton { visible: !!er.modelData.enabled; iconName: "arrow_upward"; enabled: er.index > 0; tooltipText: "Move up"; onClicked: er.move(-1) }
                        LoomIconButton { visible: !!er.modelData.enabled; iconName: "arrow_downward"; enabled: er.index < er.onCount - 1; tooltipText: "Move down"; onClicked: er.move(1) }
                        DToggle {
                            anchors.verticalCenter: parent.verticalCenter
                            checked: !!er.modelData.enabled
                            onToggled: on => er.flip(on)
                        }
                    }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Done"; onClicked: editorialDialog.close() }
            ]
        }
    }

    // --- Listen Later played thresholds (survey [N8]) -----------------------------------
    Loader {
        id: listenLaterDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: listenLaterDialog
            dialogWidth: 540
            readonly property var durationStops: [
                { label: "Never", value: 0 }, { label: "15 min", value: 900 },
                { label: "30 min", value: 1800 }, { label: "1 hr", value: 3600 }, { label: "2 hrs", value: 7200 }
            ]
            readonly property var percentStops: [
                { label: "Never", value: 0.0 }, { label: "25%", value: 0.25 },
                { label: "50%", value: 0.5 }, { label: "75%", value: 0.75 }, { label: "100%", value: 1.0 }
            ]
            readonly property int durIndex: {
                const cur = Roon.listenLaterPrefs.duration !== undefined ? Roon.listenLaterPrefs.duration : 1800;
                const i = durationStops.findIndex(s => s.value === cur);
                return i >= 0 ? i : 2;
            }
            readonly property int pctIndex: {
                const cur = Roon.listenLaterPrefs.percent !== undefined ? Roon.listenLaterPrefs.percent : 0.25;
                const i = percentStops.findIndex(s => Math.abs(s.value - cur) < 0.01);
                return i >= 0 ? i : 1;
            }
            heading: "Listen Later"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Style.onSurfaceVariant
                text: Roon.listenLaterPrefs.loaded
                    ? "Move content to the Played section after either:"
                    : "Move content to the Played section after either: (connect to your Core to change these)"
            }
            Column {
                width: parent.width
                spacing: Style.spacingXS
                enabled: !!Roon.listenLaterPrefs.loaded
                opacity: enabled ? 1 : 0.45
                LineText { text: "Duration played"; font.weight: Style.fontWeightMedium }
                LoomSlider {
                    width: parent.width
                    from: 0; to: 4
                    value: listenLaterDialog.durIndex
                    onMoved: v => {
                        const i = Math.max(0, Math.min(4, Math.round(v)));
                        Roon.setListenLaterThreshold("duration", listenLaterDialog.durationStops[i].value);
                    }
                }
                Item {
                    width: parent.width
                    height: 24
                    Repeater {
                        model: listenLaterDialog.durationStops
                        delegate: Item {
                            required property var modelData
                            required property int index
                            height: parent.height
                            width: Math.max(stopLabel.implicitWidth + 8, 44)
                            x: index === 0 ? 0
                                : index === 4 ? parent.width - width
                                : Math.round((index / 4.0) * (parent.width - 4) + 2 - width / 2)
                            LineText {
                                id: stopLabel
                                x: parent.index === 0 ? 0 : parent.index === 4 ? parent.width - width : Math.round((parent.width - width) / 2)
                                anchors.verticalCenter: parent.verticalCenter
                                text: parent.modelData.label
                                font.pixelSize: Style.fontSizeSmall
                                font.weight: parent.index === listenLaterDialog.durIndex ? Style.fontWeightMedium : Style.fontWeight
                                color: parent.index === listenLaterDialog.durIndex ? Style.primary : Style.onSurfaceVariant
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Roon.setListenLaterThreshold("duration", modelData.value)
                            }
                        }
                    }
                }
            }
            Column {
                width: parent.width
                spacing: Style.spacingXS
                enabled: !!Roon.listenLaterPrefs.loaded
                opacity: enabled ? 1 : 0.45
                LineText { text: "Percentage played (albums and tracks only)"; font.weight: Style.fontWeightMedium }
                LoomSlider {
                    width: parent.width
                    from: 0; to: 4
                    value: listenLaterDialog.pctIndex
                    onMoved: v => {
                        const i = Math.max(0, Math.min(4, Math.round(v)));
                        Roon.setListenLaterThreshold("percent", listenLaterDialog.percentStops[i].value);
                    }
                }
                Item {
                    width: parent.width
                    height: 24
                    Repeater {
                        model: listenLaterDialog.percentStops
                        delegate: Item {
                            required property var modelData
                            required property int index
                            height: parent.height
                            width: Math.max(pctLabel.implicitWidth + 8, 44)
                            x: index === 0 ? 0
                                : index === 4 ? parent.width - width
                                : Math.round((index / 4.0) * (parent.width - 4) + 2 - width / 2)
                            LineText {
                                id: pctLabel
                                x: parent.index === 0 ? 0 : parent.index === 4 ? parent.width - width : Math.round((parent.width - width) / 2)
                                anchors.verticalCenter: parent.verticalCenter
                                text: parent.modelData.label
                                font.pixelSize: Style.fontSizeSmall
                                font.weight: parent.index === listenLaterDialog.pctIndex ? Style.fontWeightMedium : Style.fontWeight
                                color: parent.index === listenLaterDialog.pctIndex ? Style.primary : Style.onSurfaceVariant
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Roon.setListenLaterThreshold("percent", modelData.value)
                            }
                        }
                    }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Done"; onClicked: listenLaterDialog.close() }
            ]
        }
    }

    // --- Create / Edit / Delete profile (Account::CreateProfile, Profile::Edit, Profile::Delete) --
    signal manageServices
    Loader {
        id: profileDlgLoader
        active: false
        sourceComponent: ProfileDialog { id: profileDlg; onManageServices: root.manageServices() }
    }

    // --- Extension authorizations (RoonApi::Authorizations) -----------------------------
    Loader {
        id: authorizationsDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: authorizationsDialog
            dialogWidth: 540
            heading: "Authorizations"
            bodySpacing: Style.spacingL
            Column {
                    id: authCol
                    width: parent.width
                    spacing: 2
                    Repeater {
                        id: authRep
                        model: Roon.extensionAuthorizations
                        delegate: ListRow {
                            id: arow
                            required property var modelData
                            required property int index
                            width: authCol.width
                            height: authText.implicitHeight + Style.spacingM * 2
                            first: index === 0
                            last: index === authRep.count - 1
                            interactive: false
                            // Roon's row: the publisher (large, in the accent), the name and "Version <v>", where it was last seen.
                            Column {
                                id: authText
                                anchors.left: parent.left
                                anchors.right: revokeBtn.left
                                anchors.rightMargin: Style.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                LineText { width: parent.width; text: arow.modelData.publisher || arow.modelData.extensionId || ""; font.pixelSize: Style.fontSizeLarge; color: Style.primary }
                                LineText { width: parent.width; text: arow.modelData.name || "" }
                                LineText { width: parent.width; visible: !!arow.modelData.version; text: "Version " + (arow.modelData.version || ""); font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                                LineText { width: parent.width; text: arow.modelData.connected ? "Connected" : (arow.modelData.lastSeenText || (arow.modelData.lastIp ? "Last seen at " + arow.modelData.lastIp : "")); visible: text !== ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                                LineText { width: parent.width; visible: !!arow.modelData.servicesText; text: arow.modelData.servicesText || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                                Row {
                                    spacing: Style.spacingM
                                    visible: !!arow.modelData.email || !!arow.modelData.website
                                    LinkText {
                                        visible: !!arow.modelData.email
                                        text: arow.modelData.email || ""
                                        color: Style.primary
                                        font.pixelSize: Style.fontSizeSmall
                                        // Roon's email link copies the address: "Copied to clipboard" / "Failed to copy to clipboard".
                                        onActivated: { authClip.copy(arow.modelData.email); Roon.message("Copied to clipboard"); }
                                    }
                                    LinkText { visible: !!arow.modelData.website; text: "Website"; color: Style.primary; font.pixelSize: Style.fontSizeSmall; onActivated: Ui.openWebLink(arow.modelData.website) }
                                }
                                ClipboardHelper { id: authClip }
                            }
                            LoomButton {
                                id: revokeBtn
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                variant: "outlined"
                                buttonHeight: Style.buttonHeightXS
                                text: "Revoke"
                                onClicked: Roon.revokeAuthorization(arow.modelData.oid)
                            }
                        }
                    }
                    LineText {
                        visible: authRep.count === 0
                        width: authCol.width
                        topPadding: Style.spacingM
                        bottomPadding: Style.spacingM
                        color: Style.onSurfaceVariant
                        text: "No authorized extensions."
                    }
                }
            buttons: [
                LoomButton { variant: "text"; text: "Done"; onClicked: authorizationsDialog.close() }
            ]
        }
    }

    // --- Manual Core IP / hostname (for Tailscale / routed subnets) ----------------------
    Loader {
        id: manualCoreDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: manualCoreDialog
            dialogWidth: 480
            property alias input: manualCoreInput
            onOpened: { manualCoreInput.forceActiveFocus(); manualCoreInput.selectAll(); }
            property bool invalid: false
            onAboutToShow: invalid = false
            function submit() {
                if (manualCoreInput.text.trim() === "") { invalid = true; return; }
                Roon.connectManualCore(manualCoreInput.text.trim());
                close();
            }
            heading: "Need help finding your Roon Server?"
            bodySpacing: Style.spacingL
            Text {
                width: parent.width; wrapMode: Text.WordWrap; color: Style.onSurfaceVariant; textFormat: Text.RichText
                font.family: Style.fontFamily; font.pixelSize: Style.fontSizeMedium
                text: "To connect to a Roon Server on another device, please check that:<br><br>&bull; This Loom is connected to your network.<br>&bull; The other device is powered on and connected to your network.<br>&bull; Roon Server is running on the other device.<br>&bull; Roon Server on the other device is configured to accept "
                      + "Remote connections."
                      + "<br><br>If you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan."
                onLinkActivated: link => Ui.openExternal(link)
            }
            Column {
                width: parent.width; spacing: Style.spacingXS
                LoomTextField {
                    id: manualCoreInput
                    width: parent.width
                    placeholderText: "IP address or hostname   (ex. 1.2.3.4)"
                    onAccepted: manualCoreDialog.submit()
                }
                LineText { visible: manualCoreDialog.invalid; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Please enter a valid IP address or hostname to scan"; color: Style.error }
            }
            buttons: [
                LoomButton {
                        visible: Roon.manualCoreHost !== ""
                        variant: "text"
                        text: "Clear"
                        onClicked: { Roon.connectManualCore(""); manualCoreDialog.close(); }
                    },
                LoomButton { variant: "text"; text: "Cancel"; onClicked: manualCoreDialog.close() },
                LoomButton { variant: "filled"; text: "Scan"; onClicked: manualCoreDialog.submit() }
            ]
        }
    }

    // --- RAAT Endpoint Name ---------------------------------------------------------------
    Loader {
        id: raatNameDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: raatNameDialog
            dialogWidth: 460
            property alias input: raatNameInput
            onOpened: { raatNameInput.forceActiveFocus(); raatNameInput.selectAll(); }
            function submit() {
                Roon.setRaatEndpointConfig({ name: raatNameInput.text.trim() });
                close();
            }
            heading: "RAAT endpoint name"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant
                text: "How this device appears under Roon's Settings › Audio. Leave blank to use the default hostname."
            }
            LoomTextField {
                id: raatNameInput
                width: parent.width
                onAccepted: raatNameDialog.submit()
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: raatNameDialog.close() },
                LoomButton { variant: "filled"; text: "Save"; onClicked: raatNameDialog.submit() }
            ]
        }
    }

    // --- RAATflector (Tailscale / L3 VPN playback) ---------------------------------------
    Loader {
        id: raatflectorDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: raatflectorDialog
            dialogWidth: 500
            property alias serverInput: raatflectorServerInput
            property alias tokenInput: raatflectorTokenInput
            onOpened: { raatflectorServerInput.forceActiveFocus(); raatflectorServerInput.selectAll(); }
            function submit() {
                Roon.setRaatEndpointConfig({
                    raatflectorServer: raatflectorServerInput.text.trim(),
                    raatflectorToken: raatflectorTokenInput.text.trim()
                });
                close();
            }
            heading: "RAATflector (Tailscale / VPN)"
            bodySpacing: Style.spacingL
            LineText {
                width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant
                text: "Reflects Roon SOOD discovery across Tailscale or L3 VPNs. Audio and clock traffic still go directly peer-to-peer."
            }
            Column {
                width: parent.width; spacing: Style.spacingXS
                LineText { text: "Server address (host:port, default port 9004)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                LoomTextField {
                    id: raatflectorServerInput
                    width: parent.width
                    onAccepted: raatflectorDialog.submit()
                }
            }
            Column {
                width: parent.width; spacing: Style.spacingXS
                LineText { text: "Shared token (optional)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                LoomTextField {
                    id: raatflectorTokenInput
                    width: parent.width
                    echoMode: TextInput.Password
                    onAccepted: raatflectorDialog.submit()
                }
            }
            buttons: [
                LoomButton {
                        visible: !!(Roon.raatEndpoint && Roon.raatEndpoint.raatflectorServer)
                        variant: "text"; text: "Disable"
                        
                        onClicked: { Roon.setRaatEndpointConfig({ raatflectorServer: "", raatflectorToken: "" }); raatflectorDialog.close(); }
                    },
                LoomButton { variant: "text"; text: "Cancel"; onClicked: raatflectorDialog.close() },
                LoomButton { variant: "filled"; text: "Save"; onClicked: raatflectorDialog.submit() }
            ]
        }
    }

    // --- Rename Audio Zone ----------------------------------------------------------------
    Loader {
        id: renameZoneDialogLoader
        active: false
        sourceComponent: LoomDialog {
            id: renameZoneDialog
            dialogWidth: 440
            property alias input: renameZoneInput
            onOpened: { renameZoneInput.forceActiveFocus(); renameZoneInput.selectAll(); }
            function submit() {
                const name = renameZoneInput.text.trim();
                if (name && root.renameZoneOid)
                    Roon.renameAudioZone(root.renameZoneOid, name);
                close();
            }
            heading: "Rename zone"
            bodySpacing: Style.spacingL
            LoomTextField {
                id: renameZoneInput
                width: parent.width
                onAccepted: renameZoneDialog.submit()
            }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: renameZoneDialog.close() },
                LoomButton { variant: "filled"; text: "Save"; enabled: renameZoneInput.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: renameZoneDialog.submit() }
            ]
        }
    }
}
