import QtQuick
import QtQuick.Shapes
import Loom

// M3 Expressive's scalloped "cookie" shapes: `lobes` round bumps, `depth` deep. No lobes: a circle.
Shape {
    id: root
    property color color
    property int lobes: 12
    property real depth: 0.03
    property real turn: 0
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        fillColor: root.color
        strokeColor: "transparent"
        PathPolyline {
            path: {
                const out = [], n = Math.max(96, root.lobes * 24), r = Math.min(root.width, root.height) / 2;
                for (let i = 0; i <= n; ++i) {
                    const a = 2 * Math.PI * i / n;
                    const q = root.lobes > 0 ? r * (1 - root.depth + root.depth * Math.cos(root.lobes * a)) : r;
                    out.push(Qt.point(root.width / 2 + q * Math.cos(a + root.turn), root.height / 2 + q * Math.sin(a + root.turn)));
                }
                return out;
            }
        }
    }
}
