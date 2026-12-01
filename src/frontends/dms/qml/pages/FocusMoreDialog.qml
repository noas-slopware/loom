import QtQuick
import QtQuick.Controls.Basic
import Loom

// Focus "View more" ([N4]):
// - list mode (remote or local): every value of one column with counts, search field for remote
//   columns, plus Roon's "Sort by library" / "Sort alphabetically" toggle on Genres.
// - daterange mode ("Added in the last"): custom From / To import date range + quick presets.
// - range mode (Inspector Track count / Disc count): min & max sliders.
Popup {
    id: root
    focus: true
    property var column: ({})
    property var applied: []
    property string genreSort: "library"   // "library" (count desc) | "alpha" (A–Z)
    property int rangeLo: 1
    property int rangeHi: 20
    property string dateFrom: ""
    property string dateTo: ""

    readonly property string mode: column.more === "daterange" ? "daterange"
                                 : column.more === "range" ? "range" : "list"
    readonly property bool remote: column.more === "remote"
    readonly property var rawRows: remote ? ((Roon.focusMore.column === column.id ? Roon.focusMore.rows : null) || []) : (column.all || [])
    readonly property var rows: sortedRows(rawRows, column.id, genreSort)
    readonly property bool loading: remote && (Roon.focusMore.column !== column.id || !!Roon.focusMore.loading)
    signal valueClicked(var column, var value)
    signal rangeChosen(string columnId, string id, string text, var extra)

    function sortedRows(list, colId, sortBy) {
        if (!list || list.length === 0) return [];
        if (colId !== "genres" || sortBy !== "alpha") return list;
        const copy = [];
        for (let i = 0; i < list.length; i++) copy.push(list[i]);
        copy.sort((a, b) => {
            const cmp = String(a.text || "").localeCompare(String(b.text || ""));
            return cmp !== 0 ? cmp : ((b.count || 0) - (a.count || 0));
        });
        return copy;
    }

    function openRange(colId, title, minVal, maxVal, curMin, curMax) {
        column = { id: colId, title: title, more: "range", rangeMin: minVal, rangeMax: maxVal };
        rangeLo = curMin > 0 ? Math.max(minVal, Math.min(maxVal, curMin)) : minVal;
        rangeHi = curMax > 0 ? Math.max(rangeLo, Math.min(maxVal, curMax)) : maxVal;
        open();
    }

    function isoOffset(daysAgo) {
        const d = new Date(Date.now() - daysAgo * 86400000);
        const y = d.getFullYear();
        const m = String(d.getMonth() + 1).padStart(2, "0");
        const day = String(d.getDate()).padStart(2, "0");
        return y + "-" + m + "-" + day;
    }

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(540, parent ? parent.width - 48 : 540)
    height: mode === "list" ? Math.min(640, parent ? parent.height - 96 : 640)
          : mode === "daterange" ? 376 : 320
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
    }
    onAboutToShow: {
        search.text = "";
        if (mode === "daterange") {
            const existing = root.applied.find(f => f.column === "added" && String(f.id).indexOf("..") >= 0);
            if (existing) {
                const parts = String(existing.id).split("..");
                dateFrom = parts[0] || root.column.minDate || isoOffset(365);
                dateTo = parts[1] || root.column.maxDate || isoOffset(0);
            } else {
                dateFrom = root.column.minDate || isoOffset(365);
                dateTo = root.column.maxDate || isoOffset(0);
            }
            fromInput.text = dateFrom;
            toInput.text = dateTo;
        } else if (remote) {
            Roon.loadFocusMore(column.id, "");
        }
    }
    function isApplied(v) { return root.applied.some(f => f.column === root.column.id && f.id === v.id); }

    contentItem: Item {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Row {
            id: headRow
            width: parent.width
            spacing: Ui.spacingM
            StyledText {
                width: root.column.id === "genres" ? parent.width - sortBtn.width - parent.spacing : parent.width
                text: root.column.title || ""
                font.pixelSize: Ui.fontSizeXXLarge
                anchors.verticalCenter: parent.verticalCenter
            }
            DButton {
                id: sortBtn
                visible: root.mode === "list" && root.column.id === "genres"
                variant: "tonal"
                buttonHeight: Ui.buttonHeightXS
                iconName: "sort"
                text: root.genreSort === "alpha" ? "Sort alphabetically" : "Sort by library"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: {
                    genreSortMenu.items = [
                        { action: "library", text: "Sort by library", checked: root.genreSort === "library" },
                        { action: "alpha", text: "Sort alphabetically", checked: root.genreSort === "alpha" }
                    ];
                    const p = sortBtn.mapToItem(genreSortMenu.parent, 0, sortBtn.height + Ui.spacingXS);
                    genreSortMenu.x = Math.max(0, p.x - Math.max(0, genreSortMenu.implicitWidth - sortBtn.width));
                    genreSortMenu.y = p.y;
                    genreSortMenu.open();
                }
            }
        }
        DMenu {
            id: genreSortMenu
            onTriggered: action => root.genreSort = action
        }

        // --- List mode (remote or local) ------------------------------------------------
        Rectangle {
            id: searchBox
            visible: root.mode === "list" && root.remote
            anchors.top: headRow.bottom
            anchors.topMargin: Ui.spacingL
            width: parent.width
            height: visible ? 48 : 0
            radius: height / 2
            color: Theme.surfaceContainerHighest
            DIcon { id: searchIcon; x: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; name: "search"; color: Theme.onSurfaceVariant }
            TextInput {
                id: search
                anchors.left: searchIcon.right
                anchors.leftMargin: Ui.spacingM
                anchors.right: parent.right
                anchors.rightMargin: Ui.spacingL
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurface
                clip: true
                selectByMouse: true
                onTextEdited: searchDelay.restart()
                StyledText {
                    visible: search.text === ""
                    text: "Search " + (root.column.title || "").toLowerCase()
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeLarge
                }
            }
            Timer { id: searchDelay; interval: 300; onTriggered: Roon.loadFocusMore(root.column.id, search.text) }
        }
        ListView {
            id: list
            visible: root.mode === "list"
            anchors.top: searchBox.bottom
            anchors.topMargin: Ui.spacingL
            anchors.bottom: buttons.top
            anchors.bottomMargin: Ui.spacingL
            width: parent.width
            clip: true
            spacing: 2
            model: visible ? root.rows : []
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            SmoothWheel {}
            delegate: ListRow {
                id: row
                required property var modelData
                required property int index
                readonly property bool applied: root.isApplied(modelData)
                width: list.width
                height: 56
                first: index === 0
                last: index === list.count - 1
                selected: applied
                enabled: !modelData.disabled
                onClicked: root.valueClicked(root.column, modelData)
                StyledText {
                    anchors.left: parent.left
                    anchors.right: countText.left
                    anchors.rightMargin: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: row.modelData.text
                    color: row.applied ? Theme.primary : Theme.onSurface
                    font.weight: row.applied ? Ui.fontWeightBold : Theme.fontWeight
                }
                StyledText {
                    id: countText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.modelData.count >= 0
                    text: row.modelData.count
                    color: Theme.onSurfaceVariant
                    font.features: { "tnum": 1 }
                }
            }
        }
        StyledText {
            anchors.centerIn: list
            visible: root.mode === "list" && list.count === 0
            text: root.loading ? "Loading…" : "Nothing matches."
            color: Theme.onSurfaceVariant
        }

        // --- Date range mode ("Added in the last" View more) ----------------------------
        Column {
            visible: root.mode === "daterange"
            anchors.top: headRow.bottom
            anchors.topMargin: Ui.spacingL
            width: parent.width
            spacing: Ui.spacingL
            StyledText {
                width: parent.width
                text: "Filter albums imported between two dates (YYYY-MM-DD)."
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Row {
                width: parent.width
                spacing: Ui.spacingM
                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: Ui.spacingXS
                    StyledText { text: "From"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    Rectangle {
                        width: parent.width; height: 44; radius: Theme.radius("m")
                        color: Theme.surfaceContainerHighest
                        border.width: fromInput.activeFocus ? 2 : 0
                        border.color: Theme.primary
                        TextInput {
                            id: fromInput
                            anchors.fill: parent; anchors.leftMargin: Ui.spacingM; anchors.rightMargin: Ui.spacingM
                            verticalAlignment: TextInput.AlignVCenter
                            font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface
                            clip: true; selectByMouse: true
                            onTextChanged: root.dateFrom = text.trim()
                        }
                    }
                }
                Column {
                    width: (parent.width - parent.spacing) / 2
                    spacing: Ui.spacingXS
                    StyledText { text: "To"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    Rectangle {
                        width: parent.width; height: 44; radius: Theme.radius("m")
                        color: Theme.surfaceContainerHighest
                        border.width: toInput.activeFocus ? 2 : 0
                        border.color: Theme.primary
                        TextInput {
                            id: toInput
                            anchors.fill: parent; anchors.leftMargin: Ui.spacingM; anchors.rightMargin: Ui.spacingM
                            verticalAlignment: TextInput.AlignVCenter
                            font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface
                            clip: true; selectByMouse: true
                            onTextChanged: root.dateTo = text.trim()
                        }
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: [
                        { label: "Last 30 days", days: 30 },
                        { label: "Last 6 months", days: 182 },
                        { label: "This year", days: -1 },
                        { label: "All time", days: 0 }
                    ]
                    delegate: DChip {
                        required property var modelData
                        text: modelData.label
                        onClicked: {
                            const today = root.isoOffset(0);
                            if (modelData.days === 0) {
                                fromInput.text = root.column.minDate || root.isoOffset(3650);
                                toInput.text = root.column.maxDate || today;
                            } else if (modelData.days === -1) {
                                fromInput.text = new Date().getFullYear() + "-01-01";
                                toInput.text = today;
                            } else {
                                fromInput.text = root.isoOffset(modelData.days);
                                toInput.text = today;
                            }
                        }
                    }
                }
            }
        }

        // --- Int range mode (Track count / Disc count sliders) --------------------------
        Column {
            visible: root.mode === "range"
            anchors.top: headRow.bottom
            anchors.topMargin: Ui.spacingL
            width: parent.width
            spacing: Ui.spacingL
            readonly property int loBound: root.column.rangeMin || 1
            readonly property int hiBound: Math.max(loBound + 1, root.column.rangeMax || 50)
            readonly property string unit: ({ disccount: "discs", albumcount: "albums", performancecount: "recordings" })[root.column.id] || "tracks"
            StyledText {
                text: root.rangeLo + " – " + root.rangeHi + " " + parent.unit
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
                color: Theme.primary
            }
            Column {
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Minimum: " + root.rangeLo; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                DSlider {
                    width: parent.width
                    from: parent.parent.loBound
                    to: parent.parent.hiBound
                    value: root.rangeLo
                    onMoved: v => {
                        const n = Math.round(v);
                        root.rangeLo = n;
                        if (root.rangeHi < n) root.rangeHi = n;
                    }
                }
            }
            Column {
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: "Maximum: " + root.rangeHi; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                DSlider {
                    width: parent.width
                    from: parent.parent.loBound
                    to: parent.parent.hiBound
                    value: root.rangeHi
                    onMoved: v => {
                        const n = Math.round(v);
                        root.rangeHi = n;
                        if (root.rangeLo > n) root.rangeLo = n;
                    }
                }
            }
        }

        Row {
            id: buttons
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: Ui.spacingS
            DButton {
                visible: root.mode !== "list"
                variant: "text"
                text: "Cancel"
                onClicked: root.close()
            }
            DButton {
                visible: root.mode === "daterange"
                text: "Apply"
                enabled: /^\d{4}-\d{2}-\d{2}$/.test(root.dateFrom) && /^\d{4}-\d{2}-\d{2}$/.test(root.dateTo)
                onClicked: {
                    root.rangeChosen("added", root.dateFrom + ".." + root.dateTo, "Added " + root.dateFrom + " to " + root.dateTo, {});
                    root.close();
                }
            }
            DButton {
                visible: root.mode === "range"
                text: "Apply"
                onClicked: {
                    const unitName = ({ disccount: "Discs", albumcount: "Albums", performancecount: "Recordings" })[root.column.id] || "Tracks";
                    const label = unitName + ": " + root.rangeLo + "–" + root.rangeHi;
                    root.rangeChosen(root.column.id, root.rangeLo + "-" + root.rangeHi, label, { min: root.rangeLo, max: root.rangeHi });
                    root.close();
                }
            }
            DButton {
                visible: root.mode === "list"
                text: "Done"
                onClicked: root.close()
            }
        }
    }
}
