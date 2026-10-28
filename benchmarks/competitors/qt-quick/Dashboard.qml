import QtQuick
import QtQuick.Controls

Item {
    id: dash
    readonly property bool wide: width >= dashboardFixture.breakpoint
    readonly property real mainX: wide ? dashboardFixture.sidebarWidth + 2*dashboardFixture.medium + 8 : 24
    readonly property real mainWidth: width - mainX - 24
    readonly property int cardColumns: wide ? (dashboardFixture.m1?4:3) : (dashboardFixture.m1?2:1)
    readonly property var cardLabels: dashboardFixture.m1 ? [dashboardFixture.cards[0],dashboardFixture.cards[1],dashboardFixture.cards[2],"Latency: "+dashboardModel.latencyMs+" ms"] : dashboardFixture.cards
    readonly property int cardRows: Math.ceil(cardLabels.length/cardColumns)
    readonly property real chartY: 112+cardRows*48+(cardRows-1)*8+dashboardFixture.medium
    readonly property var theme: dashboardModel.dark ? fixtureStyle.dark : fixtureStyle.light
    Rectangle { anchors.fill: parent; color: dash.theme.background }
    Label { x: dash.mainX; y: 24; text: "Dashboard"; font.pixelSize: 28; color: dash.theme.text }
    Button { objectName: "dash-theme"; x: dash.width-170; y: 24; width: 146; height: 32; text: dashboardModel.dark ? "Light theme" : "Dark theme"; onClicked: dashboardModel.dark=!dashboardModel.dark }
    Row {
        x: dash.mainX; y: 64; spacing: 8
        Repeater {
            model: ["loading","ready","error"]
            Button { required property string modelData; objectName: "dash-"+modelData; width: 100; height: 32; text: modelData; onClicked: dashboardModel.state=modelData }
        }
    }
    Rectangle { objectName: "dash-sidebar"; visible: dash.wide; x: 16; y: 112; width: dashboardFixture.sidebarWidth; height: 700; color: dash.theme.surface; Label { x: 16; y: 16; text: "Overview"; color: dash.theme.text } }
    Label { objectName: "dash-loading"; visible: dashboardModel.state==="loading"; x: dash.mainX; y: 112; text: "Loading..."; color: dash.theme.text }
    Label { objectName: "dash-error-label"; visible: dashboardModel.state==="error"; x: dash.mainX; y: 112; text: dashboardFixture.error; color: dash.theme.error }
    Button { objectName: "dash-retry"; visible: dashboardModel.state==="error"; x: dash.mainX; y: 160; width: 120; height: 32; text: "Retry"; onClicked: dashboardModel.state="ready" }
    Item {
        objectName: "dash-ready-content"; anchors.fill: parent; visible: dashboardModel.state==="ready"
        Grid {
            id: cards; objectName: "dash-cards"; x: dash.mainX; y: 112; spacing: 8; columns: dash.cardColumns
            Repeater {
                model: dash.cardLabels
                MetricCard {
                    required property string modelData; required property int index
                    objectName:"dash-component-"+index; width: (dash.mainWidth-(cards.columns-1)*8)/cards.columns; height: 48
                    label:modelData;labelObjectName:"dash-card-"+index;surfaceColor:dash.theme.surface;inkColor:dash.theme.text;bodyPx:dashboardFixture.bodyPx
                }
            }
        }
        Item {
            objectName:"dash-chart"; x: dash.mainX; y: dash.chartY; width: dash.mainWidth; height: 80
            Repeater {
                model: dashboardFixture.chart
                Rectangle { required property int modelData; required property int index; objectName: "dash-point-"+index; property int sample: modelData; x: index*parent.width/8; y: 80-height; width: parent.width/8-8; height: modelData*1.5; color: dash.theme.accent }
            }
        }
        Row {
            x: dash.mainX; y: dash.chartY+96; spacing: 8
            Button { objectName: "dash-top"; width: 80; height: 32; text: "Top"; onClicked: list.positionViewAtBeginning() }
            Button { objectName: "dash-end"; width: 80; height: 32; text: "End"; onClicked: list.positionViewAtEnd() }
            Button { objectName: "dash-update"; width: 160; height: 32; text: "Update selected"; onClicked: dashboardModel.updateSelected() }
            Button { objectName:"dash-latency";visible:dashboardFixture.m1;width:160;height:32;text:"Update latency";onClicked:dashboardModel.updateLatency() }
        }
        ListView {
            id: list; objectName: "dash-list"; x: dash.mainX; y: dash.chartY+136; width: dash.mainWidth; height: dashboardFixture.viewportHeight
            clip: true; model: dashboardModel; currentIndex: -1; cacheBuffer: dashboardFixture.overscan*dashboardFixture.rowHeight; reuseItems: false
            delegate: Rectangle {
                required property string rowText; required property int rowId
                objectName: "dash-row-"+rowId; width: list.width; height: dashboardFixture.rowHeight
                color: dashboardModel.selected===rowId?dash.theme.accent:dash.theme.surface
                Label { objectName: "dash-row-text-"+parent.rowId; x: 12; anchors.verticalCenter: parent.verticalCenter; text: parent.rowText; color: dash.theme.text }
                MouseArea { anchors.fill: parent; onClicked: dashboardModel.selectRow(parent.rowId) }
            }
            ScrollBar.vertical: ScrollBar {}
        }
        Label { x: dash.mainX; y: dash.chartY+552; text: "Selected: "+dashboardModel.selected; color: dash.theme.text }
    }
}
