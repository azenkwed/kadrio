import QtQuick
import QtQuick.Shapes

Shape {
    id: icon

    required property string glyph
    required property color ink
    property bool filled: false

    width: 24
    height: 24
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        strokeColor: icon.ink
        fillColor: icon.filled ? icon.ink : "transparent"
        strokeWidth: 1.8
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg { path: icon.glyph }
    }
}
