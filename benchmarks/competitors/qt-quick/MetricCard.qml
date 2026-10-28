import QtQuick
import QtQuick.Controls

// Reusable MetricCard: presentation consumes text without owning application state.
Rectangle {
    id: card
    property string label
    property string labelObjectName
    property color surfaceColor
    property color inkColor
    property int bodyPx: 16
    readonly property string componentKind: "MetricCard"
    color: surfaceColor
    Label { objectName:card.labelObjectName; x:12; anchors.verticalCenter:parent.verticalCenter; text:card.label; color:card.inkColor; font.pixelSize:card.bodyPx }
}
