import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import Loom

// Lyrics for what plays. Synced (LRC): the current line is emphasized and kept
// centred, past lines dim, a click seeks to a line. Unsynced: plain scrolling text.
Item {
    id: root
    property real fontSize: Ui.fontSizeXLarge
    property bool centred: false
    readonly property var lyrics: Roon.lyrics

    function escapeHtml(t) {
        return t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }

    // The lyrics scroll in their own area above the credit row. Its top and bottom edges fade
    // out (an alpha mask over the layer, so it works on any backdrop) instead of cutting a line
    // of glyphs in half against the header or the credit.
    readonly property real fade: Ui.spacingXXL
    Item {
        id: scroller
        anchors.fill: parent
        anchors.bottomMargin: credit.visible ? credit.height + Ui.spacingS : 0
        layer.enabled: true
        // Soft mask: threshold in the middle with full spread turns the gradient's alpha into a
        // smooth fade (threshold 0 made it a hard cut at the first non-zero pixel).
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: fadeMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        // Synced lyrics: stable delegate heights (no height-vs-scroll fight or spring overshoot),
        // subtle scale + opacity hierarchy, and one smooth emphasized-decel glide to the active line.
        ListView {
            id: list
            anchors.fill: parent
            visible: root.lyrics.synced
            model: root.lyrics.lines
            SmoothWheel {}
            spacing: Ui.spacingXS
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: Math.max(800, height * 2)
            header: Item { height: list.height * 0.36 }
            footer: Item { height: list.height * 0.55 }

            property bool userScrolling: false
            property int lastScrolledLine: -1
            Timer { id: userScrollTimer; interval: 3000; onTriggered: list.userScrolling = false }
            onMovementStarted: { scrollAnim.stop(); userScrolling = true; userScrollTimer.restart(); }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: { scrollAnim.stop(); list.userScrolling = true; userScrollTimer.restart(); }
            }

            NumberAnimation {
                id: scrollAnim
                target: list
                property: "contentY"
                duration: 380
                easing.type: Easing.BezierSpline
                easing.bezierCurve: Ui.curveEmphasizedDecel
            }

            function scrollToCurrent(animate) {
                if (!root.lyrics.synced || list.count === 0)
                    return;
                const idx = Math.max(0, Math.min(list.count - 1, root.lyrics.current));
                list.lastScrolledLine = idx;
                const item = list.itemAtIndex(idx);
                if (!item) {
                    scrollAnim.stop();
                    list.positionViewAtIndex(idx, ListView.Center);
                    return;
                }
                const minY = list.originY;
                const maxY = Math.max(minY, list.originY + list.contentHeight - list.height);
                const target = Math.max(minY, Math.min(maxY, item.y - list.height * 0.36 + item.height / 2));
                if (!animate || Math.abs(target - list.contentY) < 2) {
                    scrollAnim.stop();
                    list.contentY = target;
                } else {
                    scrollAnim.stop();
                    scrollAnim.from = list.contentY;
                    scrollAnim.to = target;
                    scrollAnim.start();
                }
            }

            Component.onCompleted: Qt.callLater(() => list.scrollToCurrent(false))
            onCountChanged: Qt.callLater(() => list.scrollToCurrent(false))
            Connections {
                target: root.lyrics
                function onCurrentChanged() {
                    // Only scroll when the active LINE changes, never on word-sync ticks.
                    if (!list.userScrolling && root.lyrics.current !== list.lastScrolledLine)
                        Qt.callLater(() => list.scrollToCurrent(true));
                }
                function onChanged() {
                    list.userScrolling = false;
                    list.lastScrolledLine = -1;
                    Qt.callLater(() => list.scrollToCurrent(false));
                }
            }
            onHeightChanged: if (!userScrolling) Qt.callLater(() => list.scrollToCurrent(false))

            delegate: Item {
                id: line
                required property var modelData
                required property int index
                readonly property var words: modelData.words || []
                readonly property bool timedWords: words.length > 0
                readonly property int distance: Math.abs(index - root.lyrics.current)
                readonly property bool isCurrent: distance === 0
                readonly property bool sung: index <= root.lyrics.current
                readonly property real textScale: isCurrent ? 1.0 : 0.96
                readonly property bool secondVoice: modelData.voice % 2 === 1
                readonly property int alignment: root.centred ? Text.AlignHCenter : secondVoice ? Text.AlignRight : Text.AlignLeft
                // Lyrics.currentWord is 1-based count of started words; activeWord is 0-based index of the word being sung.
                readonly property int activeWord: isCurrent ? root.lyrics.currentWord - 1 : -1
                property real wordProgress: 1
                readonly property bool animateWord: isCurrent && timedWords && root.lyrics.playing && root.visible && activeWord >= 0 && activeWord < words.length

                width: list.width
                height: Math.ceil(textItem.implicitHeight) + Ui.spacingM
                opacity: isCurrent ? 1.0 : 0.42
                Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }

                // muted / accent / transparent per word; activeOnly draws just the word being sung.
                function wordsText(activeOnly) {
                    let out = "";
                    for (let i = 0; i < words.length; i++) {
                        const t = root.escapeHtml(words[i].text);
                        if (activeOnly) {
                            out += i === activeWord ? t : "<font color='transparent'>" + t + "</font>";
                            continue;
                        }
                        const c = i < activeWord || (isCurrent && activeWord >= words.length) ? Theme.primary
                                : i === activeWord ? "transparent" : Theme.onSurfaceVariant;
                        out += "<font color='" + c + "'>" + t + "</font>";
                    }
                    return out;
                }
                function restartWord() {
                    wordMotion.stop();
                    if (!isCurrent || !timedWords || activeWord < 0 || activeWord >= words.length) {
                        wordProgress = 1;
                        return;
                    }
                    const w = words[activeWord];
                    const end = w.endMs > w.ms ? w.endMs : (activeWord + 1 < words.length ? words[activeWord + 1].ms : w.ms + 400);
                    const now = root.lyrics.nowMs();
                    wordProgress = Math.max(0, Math.min(1, (now - w.ms) / Math.max(1, end - w.ms)));
                    if (!animateWord || wordProgress >= 1)
                        return;
                    wordMotion.from = wordProgress;
                    wordMotion.duration = Math.max(1, end - now);
                    wordMotion.start();
                }
                onActiveWordChanged: restartWord()
                onAnimateWordChanged: restartWord()
                NumberAnimation { id: wordMotion; target: line; property: "wordProgress"; to: 1 }

                Text {
                    id: textItem
                    width: parent.width
                    y: (parent.height - height) / 2
                    text: line.timedWords ? line.wordsText(false) : (line.modelData.text === "" ? "♪" : line.modelData.text)
                    textFormat: line.timedWords ? Text.StyledText : Text.PlainText
                    wrapMode: Text.WordWrap
                    horizontalAlignment: line.alignment
                    font.family: Theme.fontFamily
                    font.pixelSize: line.modelData.background ? root.fontSize * 0.75 : root.fontSize
                    font.italic: !!line.modelData.background
                    font.weight: line.modelData.background ? Ui.fontWeightMedium : Ui.fontWeightBold
                    lineHeight: 1.25
                    color: line.isCurrent || (line.sung && !line.timedWords && line.isCurrent) ? Theme.primary : Theme.onSurfaceVariant
                    Behavior on color { ColorAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
                    scale: line.textScale
                    transformOrigin: line.alignment === Text.AlignHCenter ? Item.Center : line.alignment === Text.AlignRight ? Item.Right : Item.Left
                    Behavior on scale { NumberAnimation { duration: 250; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveStandard } }

                    // The word being sung, tinted from muted to the accent as it goes.
                    Text {
                        anchors.fill: parent
                        visible: line.isCurrent && line.timedWords && line.activeWord >= 0 && line.activeWord < line.words.length
                        text: visible ? line.wordsText(true) : ""
                        textFormat: Text.StyledText
                        font: textItem.font
                        lineHeight: textItem.lineHeight
                        wrapMode: textItem.wrapMode
                        horizontalAlignment: textItem.horizontalAlignment
                        color: Qt.tint(Theme.onSurfaceVariant, Theme.withAlpha(Theme.primary, line.wordProgress))
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { list.userScrolling = false; list.lastScrolledLine = -1; Roon.seekMs(Math.max(0, Math.round(line.modelData.ms))); }
                }
            }
        }

        Flickable {
            id: plain
            anchors.fill: parent
            visible: !root.lyrics.synced && root.lyrics.plain !== ""
            // Room to scroll the first and last lines clear of the fades.
            topMargin: root.fade
            bottomMargin: root.fade
            contentHeight: plainText.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            // Drawn outside the faded layer, at full strength.
            ScrollBar.vertical: ScrollBar { parent: root; x: root.width - width; y: scroller.y; height: scroller.height }
            SmoothWheel {}
            StyledText {
                id: plainText
                width: parent.width
                text: root.lyrics.plain
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: root.fontSize * 0.85
                lineHeight: 1.4
                color: Theme.onSurface
                horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
            }
        }

    }
    Item {
        id: fadeMask
        width: scroller.width
        height: scroller.height
        visible: false
        layer.enabled: true
        Rectangle {
            anchors.fill: parent
            readonly property real f: height > 0 ? Math.min(0.25, root.fade / height) : 0
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: fadeMaskRect.f; color: "black" }
                GradientStop { position: 1 - fadeMaskRect.f; color: "black" }
                GradientStop { position: 1; color: "transparent" }
            }
            id: fadeMaskRect
        }
    }

    // Roon's jump_to_current_time: back to the sung line after she scrolled away.
    DIconButton {
        visible: list.visible && list.userScrolling
        z: 2
        anchors.right: parent.right
        anchors.bottom: scroller.bottom
        anchors.margins: Ui.spacingS
        variant: "tonal"
        icon: "vertical_align_center"
        tooltip: "Jump to current time"
        onClicked: { list.userScrolling = false; list.scrollToCurrent(true); }
    }
    StyledText {
        id: credit
        anchors.bottom: parent.bottom
        width: parent.width
        visible: root.lyrics.available && root.lyrics.source !== ""
        text: "Lyrics from " + root.lyrics.source
        font.pixelSize: Ui.fontSizeSmall
        color: Theme.onSurfaceVariant
        horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
    }

    Column {
        anchors.centerIn: parent
        visible: !root.lyrics.synced && root.lyrics.plain === ""
        spacing: Ui.spacingS
        DIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.lyrics.instrumental ? "music_note" : "lyrics"
            size: Ui.iconSizeLarge
        }
        StyledText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.lyrics.loading ? "Looking for lyrics…" : root.lyrics.instrumental ? "Instrumental." : "No lyrics found for this track."
            color: Theme.onSurfaceVariant
        }
    }
}
