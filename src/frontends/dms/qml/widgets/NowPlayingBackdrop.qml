import QtQuick
import QtQuick.Effects
import Loom
import qs.DCommon.Common

// Now Playing's background: the cover, blurred, over the whole page, laid out like DMS's
// Widgets/MediaArtBackdrop.qml: an explicitly sized square of side max(w, h) * 1.1 centred on
// the page (never anchors.fill), with auto padding off. A clipped full-bleed blur needs no
// padding, and MultiEffect's padding keeps the padded rect of its first frame, so after a resize
// (rail, queue pane, window) the art sat squeezed into one corner.
// The blur runs on the decoded art (<= 384 px) and that result is scaled up to the square, so it
// is equally soft in a 700 px and a 3800 px window (blurring the full-size square made a 4K-wide
// page show the faces nearly sharp) and costs the same everywhere.
// A rounded mask at page size gives the pane's corners. Two layers cross-fade on a track change.
// photoKey (Roon's "Artist photo" background) shows that photo sharp instead.
Item {
    id: root
    property string imageKey
    property string photoKey
    // Roon's overlay per page (albumblurbg / channelblurbg ...): art pages get a lighter wash than text pages, a channel the
    // heavier one, and Clean sits on black.
    property bool textPage: false
    property bool channel: false
    property bool clean: false
    property real radius: Style.cornerRadiusXL

    readonly property real extent: Math.max(width, height) * 1.1
    readonly property int decodeSize: Math.min(384, Math.max(128, Math.ceil(extent / 128) * 128))
    // Both read artBase: artUrl() builds on it.
    readonly property string artSource: { Roon.artBase; return imageKey !== "" ? Ui.imageSource(Roon.artUrl(imageKey, decodeSize)) : ""; }
    property bool showA: true

    onArtSourceChanged: sync()
    Component.onCompleted: sync()

    // DMS's A/B swap: load the new art into the back layer, promote it once it is ready.
    function sync() {
        const front = showA ? layerA : layerB;
        const back = showA ? layerB : layerA;
        if (artSource === "") {
            layerA.art = "";
            layerB.art = "";
            return;
        }
        if (front.art == artSource)
            return;
        front.finish();
        if (back.art == artSource) {
            if (back.ready)
                promote(back);
            return;
        }
        back.art = artSource;
    }
    function promote(layer) {
        const back = showA ? layerB : layerA;
        if (layer !== back || layer.art != artSource)
            return;
        showA = layer === layerA;
        layer.reveal();
    }

    // The page, rounded like the pane; masks both backgrounds.
    Item {
        id: pageMask
        anchors.fill: parent
        visible: false
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: root.radius; color: "black" }
    }

    // One page-size layer: crops the oversized squares to the page and rounds its corners.
    Item {
        anchors.fill: parent
        visible: root.photoKey === ""
        layer.enabled: visible
        layer.effect: MultiEffect {
            autoPaddingEnabled: false
            maskEnabled: true
            maskSource: pageMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }
        BlurLayer { id: layerA; front: root.showA }
        BlurLayer { id: layerB; front: !root.showA }
    }

    // Artist photo: sharp, cropped to the page, same rounded corners.
    Image {
        id: photo
        anchors.fill: parent
        visible: false
        source: { Roon.artBase; return root.photoKey !== "" ? Ui.imageSource(Roon.artUrl(root.photoKey, 1600, "16by7")) : ""; }
        sourceSize.width: 1600
        fillMode: Image.PreserveAspectCrop
        verticalAlignment: Image.AlignTop
        asynchronous: true
    }
    MultiEffect {
        anchors.fill: parent
        visible: root.photoKey !== ""
        source: photo
        maskEnabled: true
        maskSource: pageMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        opacity: photo.status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveSlowEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveSlowEffects } }
    }

    // Scrim: a flat surface tint keeps text readable over any cover, darker toward the bottom
    // where the player bar sits.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.clean && !Style.isLightMode ? Style.withAlpha("#000000", 0.9)
             : Style.withAlpha(Style.surface, (root.photoKey !== "" ? (Style.isLightMode ? 0.4 : 0.55) : (Style.isLightMode ? 0.55 : 0.6))
                                              + (root.textPage ? 0.18 : 0) + (root.channel ? 0.1 : 0))
    }
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        gradient: Gradient {
            GradientStop { position: 0.45; color: Style.withAlpha(Style.surface, 0) }
            GradientStop { position: 1.0; color: Style.withAlpha(Style.surface, 0.85) }
        }
    }

    component BlurLayer: Item {
        id: layer
        property alias art: img.source
        property bool front: false
        readonly property bool ready: img.status === Image.Ready && img.source != ""
        readonly property bool revealing: fade.running
        function reveal() { fade.restart(); }
        function finish() { fade.stop(); opacity = 1; }

        anchors.fill: parent
        z: front ? 1 : 0
        // The old art stays under the new one until the cross-fade ends.
        visible: front || layerA.revealing || layerB.revealing

        NumberAnimation {
            id: fade
            target: layer
            property: "opacity"
            from: 0
            to: 1
            duration: Style.expressiveDurations.expressiveSlowEffects
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Style.expressiveCurves.expressiveSlowEffects
        }
        Image {
            id: img
            width: root.decodeSize
            height: root.decodeSize
            visible: false
            fillMode: Image.PreserveAspectCrop
            sourceSize: Qt.size(root.decodeSize, root.decodeSize)
            asynchronous: true
            cache: true
            onStatusChanged: if (status === Image.Ready && source != "") Qt.callLater(root.promote, layer)
        }
        MultiEffect {
            width: root.decodeSize
            height: root.decodeSize
            x: (root.width - root.extent) / 2
            y: (root.height - root.extent) / 2
            transformOrigin: Item.TopLeft
            scale: root.extent / root.decodeSize
            source: img
            autoPaddingEnabled: false
            blurEnabled: true
            blurMax: 64
            blur: 1.0
            saturation: 0.1
        }
    }
}
