import QtQuick
import QtQuick.Controls.Basic
import Loom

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

    component ModalBox: Popup {
        modal: true
        dim: true
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        padding: Ui.spacingXL
        background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
        Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
        }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
    }

    // --- Customize album display (live preview tile + switches) -------------------------
    Loader {
        id: albumDisplayDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: albumDisplayDialog
            focus: true
            width: Math.min(680, parent ? parent.width - 48 : 680)
            readonly property string previewDetail: {
                const p = [];
                if (Roon.prefs.albumFormat) p.push("FLAC 48/24");
                if (Roon.prefs.albumLoudness) p.push("∫ 6");
                return p.join(" | ");
            }
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Customize album display"; font.pixelSize: Ui.fontSizeXXLarge }
                Flickable {
                  id: optsFlick
                  width: parent.width
                  height: Math.min(optsRow.height, (albumDisplayDialog.parent ? albumDisplayDialog.parent.height : 800) - 240)
                  contentHeight: optsRow.height
                  clip: true
                  boundsBehavior: Flickable.StopAtBounds
                  interactive: contentHeight > height
                  ScrollBar.vertical: ScrollBar { policy: optsFlick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                // A Flow: on a phone the preview sits above the switches (side by side, the switches' labels had no room left).
                Flow {
                    id: optsRow
                    width: parent.width
                    spacing: Ui.spacingXL
                    // Live preview tile, mirroring Roon's left preview panel.
                    Rectangle {
                        width: 208
                        height: previewCell.implicitHeight + Ui.spacingL * 2
                        radius: Theme.radius("xl")   // M3E optical nested roundness: 28 - 16 padding = 12 (CoverArt m)
                        color: Theme.surfaceContainerLow
                        // top-aligned with the switches (centred, it sat half a dialog down beside a scrolling list)
                        AlbumCell {
                            id: previewCell
                            x: Ui.spacingL
                            y: Ui.spacingL
                            width: 208 - Ui.spacingL * 2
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
                        width: Ui.compact ? parent.width : parent.width - 208 - Ui.spacingXL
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
                                restColor: Theme.surfaceContainerLow
                                onClicked: Roon.setPref(optRow.modelData.key, !optRow.modelData.on)
                                StyledText {
                                    anchors.left: parent.left
                                    anchors.right: optSw.left
                                    anchors.rightMargin: Ui.spacingM
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: optRow.modelData.label
                                    font.pixelSize: Ui.fontSizeLarge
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
                }
                DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: albumDisplayDialog.close() }
            }
        }
    }

    // --- Languages for artist and album names ------------------------------------------
    Loader {
        id: languagesDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: languagesDialog
            focus: true
            width: Math.min(540, parent ? parent.width - 48 : 540)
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
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingM
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Languages for artist and album names"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.onSurfaceVariant
                    text: "Loom will display artist and album names in the languages you can read. Order the list below to reflect which languages you're most comfortable with."
                }
                ListView {
                    id: langList
                    width: parent.width
                    height: Math.min(440, contentHeight)
                    clip: true
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    SmoothWheel {}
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
                        restColor: Theme.surfaceContainerLow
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
                        StyledText {
                            anchors.left: parent.left
                            anchors.right: langCtrl.left
                            anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            text: lr.modelData.native || lr.modelData.tag
                            font.pixelSize: Ui.fontSizeLarge
                            opacity: lr.modelData.enabled ? 1 : 0.55
                        }
                        Row {
                            id: langCtrl
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXS
                            DIconButton { visible: !!lr.modelData.enabled; icon: "arrow_upward"; enabled: lr.index > 0; tooltip: "Move up"; onClicked: lr.move(-1) }
                            DIconButton { visible: !!lr.modelData.enabled; icon: "arrow_downward"; enabled: lr.index < lr.onCount - 1; tooltip: "Move down"; onClicked: lr.move(1) }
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
                DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: languagesDialog.close() }
            }
        }
    }

    // --- Editorial sources --------------------------------------------------------------
    Loader {
        id: editorialDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: editorialDialog
            focus: true
            width: Math.min(560, parent ? parent.width - 48 : 560)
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
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingM
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Editorial sources"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.onSurfaceVariant
                    text: "Loom can display long form text like album descriptions and artist biographies from multiple sources."
                }
                ListView {
                    id: edList
                    width: parent.width
                    height: Math.min(440, contentHeight)
                    clip: true
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    SmoothWheel {}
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
                        restColor: Theme.surfaceContainerLow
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
                            anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            opacity: er.modelData.enabled ? 1 : 0.55
                            StyledText {
                                visible: er.langCode !== ""
                                text: er.langCode.toUpperCase()
                                font.pixelSize: Ui.fontSizeSmall
                                color: Theme.onSurfaceVariant
                            }
                            StyledText {
                                width: parent.width
                                text: er.modelData.name || er.modelData.source
                                font.pixelSize: Ui.fontSizeLarge
                            }
                        }
                        Row {
                            id: edCtrl
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXS
                            DIconButton { visible: !!er.modelData.enabled; icon: "arrow_upward"; enabled: er.index > 0; tooltip: "Move up"; onClicked: er.move(-1) }
                            DIconButton { visible: !!er.modelData.enabled; icon: "arrow_downward"; enabled: er.index < er.onCount - 1; tooltip: "Move down"; onClicked: er.move(1) }
                            DToggle {
                                anchors.verticalCenter: parent.verticalCenter
                                checked: !!er.modelData.enabled
                                onToggled: on => er.flip(on)
                            }
                        }
                    }
                }
                DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: editorialDialog.close() }
            }
        }
    }

    // --- Listen Later played thresholds (survey [N8]) -----------------------------------
    Loader {
        id: listenLaterDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: listenLaterDialog
            focus: true
            width: Math.min(540, parent ? parent.width - 48 : 540)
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
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Listen Later"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    color: Theme.onSurfaceVariant
                    text: Roon.listenLaterPrefs.loaded
                        ? "Move content to the Played section after either:"
                        : "Move content to the Played section after either: (connect to your Core to change these)"
                }
                Column {
                    width: parent.width
                    spacing: Ui.spacingXS
                    enabled: !!Roon.listenLaterPrefs.loaded
                    opacity: enabled ? 1 : 0.45
                    StyledText { text: "Duration played"; font.weight: Ui.fontWeightMedium }
                    DSlider {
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
                                StyledText {
                                    id: stopLabel
                                    x: parent.index === 0 ? 0 : parent.index === 4 ? parent.width - width : Math.round((parent.width - width) / 2)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: parent.modelData.label
                                    font.pixelSize: Ui.fontSizeSmall
                                    font.weight: parent.index === listenLaterDialog.durIndex ? Ui.fontWeightMedium : Theme.fontWeight
                                    color: parent.index === listenLaterDialog.durIndex ? Theme.primary : Theme.onSurfaceVariant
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
                    spacing: Ui.spacingXS
                    enabled: !!Roon.listenLaterPrefs.loaded
                    opacity: enabled ? 1 : 0.45
                    StyledText { text: "Percentage played (albums and tracks only)"; font.weight: Ui.fontWeightMedium }
                    DSlider {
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
                                StyledText {
                                    id: pctLabel
                                    x: parent.index === 0 ? 0 : parent.index === 4 ? parent.width - width : Math.round((parent.width - width) / 2)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: parent.modelData.label
                                    font.pixelSize: Ui.fontSizeSmall
                                    font.weight: parent.index === listenLaterDialog.pctIndex ? Ui.fontWeightMedium : Theme.fontWeight
                                    color: parent.index === listenLaterDialog.pctIndex ? Theme.primary : Theme.onSurfaceVariant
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
                DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: listenLaterDialog.close() }
            }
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
        sourceComponent: ModalBox {
            id: authorizationsDialog
            focus: true
            width: Math.min(540, parent ? parent.width - 48 : 540)
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Authorizations"; font.pixelSize: Ui.fontSizeXXLarge }
                Flickable {
                    width: parent.width
                    height: Math.min(authCol.implicitHeight, 360)
                    contentHeight: authCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    SmoothWheel {}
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
                                height: authText.implicitHeight + Ui.spacingM * 2
                                first: index === 0
                                last: index === authRep.count - 1
                                interactive: false
                                restColor: Theme.surfaceContainerLow
                                // Roon's row: the publisher (large, in the accent), the name and "Version <v>", where it was last seen.
                                Column {
                                    id: authText
                                    anchors.left: parent.left
                                    anchors.right: revokeBtn.left
                                    anchors.rightMargin: Ui.spacingM
                                    anchors.verticalCenter: parent.verticalCenter
                                    StyledText { width: parent.width; text: arow.modelData.publisher || arow.modelData.extensionId || ""; font.pixelSize: Ui.fontSizeLarge; color: Theme.primary }
                                    StyledText { width: parent.width; text: arow.modelData.name || "" }
                                    StyledText { width: parent.width; visible: !!arow.modelData.version; text: "Version " + (arow.modelData.version || ""); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                    StyledText { width: parent.width; text: arow.modelData.connected ? "Connected" : (arow.modelData.lastSeenText || (arow.modelData.lastIp ? "Last seen at " + arow.modelData.lastIp : "")); visible: text !== ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                    StyledText { width: parent.width; visible: !!arow.modelData.servicesText; text: arow.modelData.servicesText || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                    Row {
                                        spacing: Ui.spacingM
                                        visible: !!arow.modelData.email || !!arow.modelData.website
                                        LinkText {
                                            visible: !!arow.modelData.email
                                            text: arow.modelData.email || ""
                                            color: Theme.primary
                                            font.pixelSize: Ui.fontSizeSmall
                                            // Roon's email link copies the address: "Copied to clipboard" / "Failed to copy to clipboard".
                                            onActivated: { authClip.copy(arow.modelData.email); Roon.message("Copied to clipboard"); }
                                        }
                                        LinkText { visible: !!arow.modelData.website; text: "Website"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink(arow.modelData.website) }
                                    }
                                    ClipboardHelper { id: authClip }
                                }
                                DButton {
                                    id: revokeBtn
                                    readonly property bool isSelf: arow.modelData.extensionId === Roon.selfExtensionId
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    variant: isSelf ? "tonal" : "outlined"
                                    enabled: !isSelf
                                    buttonHeight: Ui.buttonHeightXS
                                    text: isSelf ? "Required" : "Revoke"
                                    onClicked: if (!isSelf) Roon.revokeAuthorization(arow.modelData.oid)
                                }
                            }
                        }
                        StyledText {
                            visible: authRep.count === 0
                            width: authCol.width
                            topPadding: Ui.spacingM
                            bottomPadding: Ui.spacingM
                            color: Theme.onSurfaceVariant
                            text: "No authorized extensions."
                        }
                    }
                }
                DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: authorizationsDialog.close() }
            }
        }
    }

    // --- Manual Core IP / hostname (for Tailscale / routed subnets) ----------------------
    Loader {
        id: manualCoreDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: manualCoreDialog
            property alias input: manualCoreInput
            focus: true
            width: Math.min(480, parent ? parent.width - 48 : 480)
            onOpened: { manualCoreInput.forceActiveFocus(); manualCoreInput.selectAll(); }
            property bool invalid: false
            onAboutToShow: invalid = false
            function submit() {
                if (manualCoreInput.text.trim() === "") { invalid = true; return; }
                Roon.connectManualCore(manualCoreInput.text.trim());
                close();
            }
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Need help finding your Roon Server?"; font.pixelSize: Ui.fontSizeXXLarge }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap; color: Theme.onSurfaceVariant; textFormat: Text.RichText
                    font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium
                    text: "To connect to a Roon Server on another device, please check that:<br><br>&bull; This Loom is connected to your network.<br>&bull; The other device is powered on and connected to your network.<br>&bull; Roon Server is running on the other device.<br>&bull; Roon Server on the other device is configured to accept "
                          + "Remote connections."
                          + "<br><br>If you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan."
                    onLinkActivated: link => Ui.openExternal(link)
                }
                Column {
                    width: parent.width; spacing: Ui.spacingXS
                    Rectangle {
                        width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                        border.width: manualCoreInput.activeFocus ? 2 : 0; border.color: Theme.primary
                        TextInput {
                            id: manualCoreInput
                            anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                            verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                            onAccepted: manualCoreDialog.submit()
                            Text { visible: parent.text === ""; anchors.fill: parent; verticalAlignment: Text.AlignVCenter; text: "IP address or hostname   (ex. 1.2.3.4)"; font: parent.font; color: Theme.onSurfaceVariant }
                        }
                    }
                    StyledText { visible: manualCoreDialog.invalid; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Please enter a valid IP address or hostname to scan"; color: Theme.error }
                }
                Item {
                    width: parent.width
                    height: Ui.buttonHeightS
                    DButton {
                        visible: Roon.manualCoreHost !== ""
                        variant: "text"
                        text: "Clear"
                        anchors.left: parent.left
                        anchors.leftMargin: -Ui.spacingL
                        onClicked: { Roon.connectManualCore(""); manualCoreDialog.close(); }
                    }
                    Row {
                        anchors.right: parent.right
                        spacing: Ui.spacingS
                        DButton { variant: "text"; text: "Cancel"; onClicked: manualCoreDialog.close() }
                        DButton { variant: "filled"; text: "Scan"; onClicked: manualCoreDialog.submit() }
                    }
                }
            }
        }
    }

    // --- RAAT Endpoint Name ---------------------------------------------------------------
    Loader {
        id: raatNameDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: raatNameDialog
            property alias input: raatNameInput
            focus: true
            width: Math.min(460, parent ? parent.width - 48 : 460)
            onOpened: { raatNameInput.forceActiveFocus(); raatNameInput.selectAll(); }
            function submit() {
                Roon.setRaatEndpointConfig({ name: raatNameInput.text.trim() });
                close();
            }
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "RAAT endpoint name"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText {
                    width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
                    text: "How this device appears under Roon's Settings › Audio. Leave blank to use the default hostname."
                }
                Rectangle {
                    width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                    border.width: raatNameInput.activeFocus ? 2 : 0; border.color: Theme.primary
                    TextInput {
                        id: raatNameInput
                        anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                        verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                        onAccepted: raatNameDialog.submit()
                    }
                }
                Row {
                    anchors.right: parent.right; spacing: Ui.spacingS
                    DButton { variant: "text"; text: "Cancel"; onClicked: raatNameDialog.close() }
                    DButton { variant: "filled"; text: "Save"; onClicked: raatNameDialog.submit() }
                }
            }
        }
    }

    // --- RAATflector (Tailscale / L3 VPN playback) ---------------------------------------
    Loader {
        id: raatflectorDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: raatflectorDialog
            property alias serverInput: raatflectorServerInput
            property alias tokenInput: raatflectorTokenInput
            focus: true
            width: Math.min(500, parent ? parent.width - 48 : 500)
            onOpened: { raatflectorServerInput.forceActiveFocus(); raatflectorServerInput.selectAll(); }
            function submit() {
                Roon.setRaatEndpointConfig({
                    raatflectorServer: raatflectorServerInput.text.trim(),
                    raatflectorToken: raatflectorTokenInput.text.trim()
                });
                close();
            }
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "RAATflector (Tailscale / VPN)"; font.pixelSize: Ui.fontSizeXXLarge }
                StyledText {
                    width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
                    text: "Reflects Roon SOOD discovery across Tailscale or L3 VPNs. Audio and clock traffic still go directly peer-to-peer."
                }
                Column {
                    width: parent.width; spacing: Ui.spacingXS
                    StyledText { text: "Server address (host:port, default port 9004)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    Rectangle {
                        width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                        border.width: raatflectorServerInput.activeFocus ? 2 : 0; border.color: Theme.primary
                        TextInput {
                            id: raatflectorServerInput
                            anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                            verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                            onAccepted: raatflectorDialog.submit()
                        }
                    }
                }
                Column {
                    width: parent.width; spacing: Ui.spacingXS
                    StyledText { text: "Shared token (optional)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    Rectangle {
                        width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                        border.width: raatflectorTokenInput.activeFocus ? 2 : 0; border.color: Theme.primary
                        TextInput {
                            id: raatflectorTokenInput
                            anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                            verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                            echoMode: TextInput.Password
                            onAccepted: raatflectorDialog.submit()
                        }
                    }
                }
                Item {
                    width: parent.width; height: Ui.buttonHeightS
                    DButton {
                        visible: !!(Roon.raatEndpoint && Roon.raatEndpoint.raatflectorServer)
                        variant: "text"; text: "Disable"
                        anchors.left: parent.left; anchors.leftMargin: -Ui.spacingL
                        onClicked: { Roon.setRaatEndpointConfig({ raatflectorServer: "", raatflectorToken: "" }); raatflectorDialog.close(); }
                    }
                    Row {
                        anchors.right: parent.right; spacing: Ui.spacingS
                        DButton { variant: "text"; text: "Cancel"; onClicked: raatflectorDialog.close() }
                        DButton { variant: "filled"; text: "Save"; onClicked: raatflectorDialog.submit() }
                    }
                }
            }
        }
    }

    // --- Rename Audio Zone ----------------------------------------------------------------
    Loader {
        id: renameZoneDialogLoader
        active: false
        sourceComponent: ModalBox {
            id: renameZoneDialog
            property alias input: renameZoneInput
            focus: true
            width: Math.min(440, parent ? parent.width - 48 : 440)
            onOpened: { renameZoneInput.forceActiveFocus(); renameZoneInput.selectAll(); }
            function submit() {
                const name = renameZoneInput.text.trim();
                if (name && root.renameZoneOid)
                    Roon.renameAudioZone(root.renameZoneOid, name);
                close();
            }
            contentItem: Column {
                Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
                spacing: Ui.spacingL
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Rename zone"; font.pixelSize: Ui.fontSizeXXLarge }
                Rectangle {
                    width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                    border.width: renameZoneInput.activeFocus ? 2 : 0; border.color: Theme.primary
                    TextInput {
                        id: renameZoneInput
                        anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                        verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                        onAccepted: renameZoneDialog.submit()
                    }
                }
                Row {
                    anchors.right: parent.right; spacing: Ui.spacingS
                    DButton { variant: "text"; text: "Cancel"; onClicked: renameZoneDialog.close() }
                    DButton { variant: "filled"; text: "Save"; enabled: renameZoneInput.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: renameZoneDialog.submit() }
                }
            }
        }
    }
}
