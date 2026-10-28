import QtQuick
import QtQuick.Controls

Item {
    id: editor
    readonly property var theme: editorModel.dark?fixtureStyle.dark:fixtureStyle.light
    readonly property real rightX: width-editorFixture.right
    readonly property real centerWidth: width-editorFixture.left-editorFixture.right
    Rectangle { anchors.fill: parent; color: editor.theme.background }
    Button { objectName: "editor-save"; x:16; y:16; width:120; height:32; text:"Save (Ctrl+S)"; onClicked:editorModel.save() }
    Label { objectName:"editor-saves"; x:152; y:24; text:"Saved: "+editorModel.saves; color:editor.theme.text }
    Button { objectName:"editor-theme"; x:editor.width-160; y:16; width:144; height:32; text:editorModel.dark?"Light theme":"Dark theme"; onClicked:editorModel.dark=!editorModel.dark }
    Shortcut { sequence:"Ctrl+S"; enabled:editor.visible; onActivated:editorModel.save() }
    Rectangle {
        objectName:"editor-tree"; x:0; y:80; width:editorFixture.left; height:editor.height-96; color:editor.theme.surface
        Rectangle {
            objectName:"editor-scene"; x:16; y:16; width:parent.width-32; height:32; border.width:1; border.color:editor.theme.accent; color:editor.theme.surface
            Label { objectName:"editor-scene-label"; anchors.centerIn:parent; text:"Scene"; color:editor.theme.text }
            DropArea { anchors.fill:parent; keys:["scene-node"]; onDropped: function(drop) { if(editorModel.dropNode(drop.source.nodeId,"Scene")) drop.acceptProposedAction(); else drop.accepted=false; } }
        }
        Repeater {
            model:editorFixture.nodes
            Rectangle {
                id: row
                required property int index; required property string modelData
                property int nodeId:index
                objectName:"editor-"+modelData; x:32; y:72+index*48; width:editorFixture.left-48; height:32
                color:editorModel.selection===modelData?editor.theme.accent:editor.theme.surface
                Label { objectName:"editor-label-"+row.modelData; x:8; anchors.verticalCenter:parent.verticalCenter; text:row.modelData; color:editor.theme.text }
                Rectangle {
                    id: ghost; width:110; height:32; visible:Drag.active; color:editor.theme.accent; z:10
                    Drag.active:mouse.drag.active; Drag.source:row; Drag.keys:["scene-node"]; Drag.supportedActions:Qt.MoveAction; Drag.hotSpot.x:55; Drag.hotSpot.y:16
                    Label { anchors.centerIn:parent; text:row.modelData; color:editor.theme.text }
                }
                MouseArea { id:mouse; anchors.fill:parent; drag.target:ghost; onClicked:editorModel.selectNode(row.index); onReleased:{ ghost.Drag.drop(); ghost.x=0; ghost.y=0; } }
            }
        }
    }
    Rectangle {
        objectName:"editor-center"; x:editorFixture.left; y:80; width:editor.centerWidth; height:editor.height-96; color:editor.theme.surface
        Rectangle {
            objectName:"editor-viewport"; x:16; y:16; width:parent.width-32; height:editor.height-340; color:editor.theme.background
            Label { objectName:"editor-viewport-label"; anchors.centerIn:parent; text:editorFixture.viewport; color:editor.theme.text }
        }
        Column {
            x:16; y:editor.height-300; spacing:12
            Label { text:"Console"; font.pixelSize:20; color:editor.theme.text }
            Repeater { model:editorFixture.console; Label { required property int index; required property string modelData; objectName:"editor-console-"+index; text:modelData; color:editor.theme.text } }
        }
    }
    Rectangle {
        objectName:"editor-inspector"; x:editor.rightX; y:80; width:editorFixture.right; height:editor.height-96; color:editor.theme.surface
        Label { x:16; y:16; text:"Inspector"; font.pixelSize:24; color:editor.theme.text }
        Label { objectName:"editor-selection"; x:16; y:64; text:editorModel.selection; color:editor.theme.text }
        Repeater { model:["X","Y","Z"]; Label { required property int index; required property string modelData; x:16; y:116+index*48; text:modelData; color:editor.theme.text } }
        TextField { objectName:"editor-x"; x:64; y:108; width:200; height:32; text:editorModel.x; onTextEdited:editorModel.x=text }
        TextField { objectName:"editor-y"; x:64; y:156; width:200; height:32; text:editorModel.y; onTextEdited:editorModel.y=text }
        TextField { objectName:"editor-z"; x:64; y:204; width:200; height:32; text:editorModel.z; onTextEdited:editorModel.z=text }
        Label { x:16; y:270; text:"Accepted drops: "+editorModel.drops; color:editor.theme.text }
    }
}
