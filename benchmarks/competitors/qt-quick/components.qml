import QtQuick

Grid {
    id: grid
    required property var units
    required property int breakpoint
    required property int wideColumns
    required property int narrowColumns
    required property int inset
    required property int gap
    required property int cellHeight

    columns: width >= breakpoint ? wideColumns : narrowColumns
    spacing: gap
    padding: cards.count > 0 ? inset : 0

    Repeater {
        id: cards
        model: grid.units
        delegate: Rectangle {
            required property int unitId
            required property int unitVersion
            required property string unitLabel
            property alias displayedLabel: caption.text
            objectName: "r4-unit"
            width: (grid.width - 2 * grid.inset - (grid.columns - 1) * grid.gap) / grid.columns
            height: grid.cellHeight
            color: "#202737"
            Text {
                id: caption
                anchors.centerIn: parent
                color: "white"
                font.pixelSize: 16
                text: parent.unitLabel
            }
        }
    }
}
