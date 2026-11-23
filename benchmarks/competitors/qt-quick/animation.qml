import QtQuick

Rectangle {
    id: scene
    color: "#111827"
    width: 480
    height: 900
    property int firstRow: 0
    property int inset: 0
    property int markerX: 24
    property real markerOpacity: 0.25

    Item {
        x: 16
        y: 16
        width: 320
        height: 400
        clip: true
        Repeater {
            model: 11
            Rectangle {
                required property int index
                readonly property int row: scene.firstRow + index
                x: 0
                y: index * 40 - scene.inset
                width: 320
                height: 40
                color: Qt.rgba((64 + row % 96) / 255, (64 + Math.floor(row / 96) % 96) / 255,
                               (64 + Math.floor(row / 9216)) / 255, 1)
            }
        }
    }
    Rectangle {
        y: 450
        width: 24
        height: 24
        color: "white"
        opacity: scene.markerOpacity
        transform: Translate { x: scene.markerX }
    }
}
