import QtQuick
import QtQuick.Layouts
import LoomKirigami

// A page as a picture to share: the page itself, drawn for a phone-shaped canvas of 1080 px width, with "My Year" for
// "Your Year" and Loom's name under it. Drawn at its real size; whoever shows it scales it down.
Rectangle {
    id: card
    property var page: ({})
    property int year: 0
    property bool feed: false              // 4:5 instead of 9:16
    readonly property bool ready: body.st.ready && fitted
    readonly property real side: 84
    readonly property real room: foot.y - side * 0.5 - head

    readonly property real head: feed ? 76 : 190

    // Shown much smaller than it is: without mipmaps its texts would be ragged.
    layer.enabled: true
    layer.smooth: true
    layer.mipmap: true

    width: 1080
    height: feed ? 1350 : 1920
    gradient: Gradient {
        GradientStop { position: 0; color: body.st.topTint }
        GradientStop { position: 1; color: body.st.bottomTint }
    }

    readonly property var shown: {
        const p = card.page || ({});
        return p.kind === "opening" ? Object.assign({}, p, { headline: String(p.headline || "").replace("Your Year", "My Year") }) : p;
    }
    // What is too high for the canvas gets smaller step by step (and wider inside, so it still fills it).
    property real fit: 1
    readonly property bool fitted: body.implicitHeight * fit <= room + 1 || fit <= 0.4
    onShownChanged: fit = 1
    onFeedChanged: fit = 1
    function shrink() {
        if (!fitted)
            fit = Math.max(0.4, fit * Math.max(0.85, Math.min(0.98, Math.sqrt(room / (body.implicitHeight * fit)))));
    }
    onFitChanged: Qt.callLater(shrink)

    YearPage {
        id: body
        card: true
        wide: false
        k: 2.62
        data_: card.shown
        maxH: card.room
        x: card.side
        y: card.head + Math.max(0, (card.room - implicitHeight * card.fit) / 2)
        width: (card.width - 2 * card.side) / card.fit
        height: implicitHeight
        scale: card.fit
        transformOrigin: Item.TopLeft
        onImplicitHeightChanged: Qt.callLater(card.shrink)
    }

    RowLayout {
        id: foot
        x: card.side
        width: card.width - 2 * card.side
        y: card.height - height - (card.feed ? 56 : 150)
        spacing: 16
        YearText { st: body.st; runs: "My Year On Record " + card.year; size: 32; strong: true; color: body.st.dim }
        Image { source: "qrc:/loom/icons/codes.noa.Loom.svg"; sourceSize: Qt.size(96, 96); Layout.preferredWidth: 48; Layout.preferredHeight: 48 }
        YearText { st: body.st; runs: "Loom"; size: 32; strong: true; color: body.st.dim; Layout.fillWidth: false }
    }
}
