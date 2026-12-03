import QtQuick
import QtQuick.Shapes

import Colors

Item {
    Repeater {
        model: 4

        delegate: Shape {
            required property int index
            readonly property bool rightSide: index === 1 || index === 2
            readonly property bool bottomSide: index >= 2

            width: 19
            height: 19
            x: rightSide ? parent.width - width : 0
            y: bottomSide ? parent.height - height : 0
            rotation: index * 90
            visible: index === 1 || index === 3

            ShapePath {
                fillColor: Colors.postcardCorner
                strokeColor: Colors.postcardCornerEdge
                strokeWidth: 1.5
                startX: 1; startY: 18
                PathLine { x: 1; y: 1 }
                PathLine { x: 18; y: 1 }
                PathLine { x: 1; y: 18 }
            }
        }
    }
}
