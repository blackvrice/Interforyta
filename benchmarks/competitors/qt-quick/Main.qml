import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    visible: true
    width: screen === 0 ? 1000 : 1440
    height: screen === 0 ? 700 : 900
    title: "GraphicsUI / Qt Quick experiment"
    property int screen: 0
    property bool dark: settingsModel.dark
    property int saves: 0
    property bool invalid: false
    property int selected: -1
    property string loadState: "ready"
    readonly property var theme: dark ? fixtureStyle.dark : fixtureStyle.light
    readonly property color ink: theme.text
    readonly property color surface: theme.surface
    color: theme.background
    palette.windowText: ink
    palette.text: ink
    palette.buttonText: ink
    palette.button: surface
    palette.base: surface
    palette.highlight: theme.accent
    font.family: fixtureStyle.fontFamily
    font.pixelSize: fixtureStyle.bodyPx
    function runFixture() {
        if (screen !== 0) return true // screen presence only; no Editor/List interaction claim
        settingsModel.volume = 75
        settingsModel.notifications = false
        settingsModel.language = "한국어"
        settingsModel.username = ""
        saveButton.clicked()
        if (!settingsModel.invalid || settingsModel.saveCount !== 0) return false
        settingsModel.username = "홍길동"
        settingsModel.dark = false
        saveButton.clicked()
        return settingsModel.saveCount === 1 && !settingsModel.invalid && volume.value === 75 && language.currentText === "한국어"
    }
    Shortcut { sequence: "Ctrl+S"; onActivated: ++root.saves }
    Item {
        anchors.fill: parent
        visible: root.screen === 0
        Rectangle { x: fixtureStyle.panel.x; y: fixtureStyle.panel.y; width: fixtureStyle.panel.w; height: fixtureStyle.panel.h; color: root.surface }
        Label { x: 24; y: 24; width: 500; height: 36; text: "Settings"; font.pixelSize: fixtureStyle.headingPx }
        Label { x: 24; y: fixtureStyle.volumeLabelY; text: "Volume" }
        Slider { id: volume; objectName: "volume"; x: fixtureStyle.controls.volume.x; y: fixtureStyle.controls.volume.y; width: fixtureStyle.controls.volume.w; height: fixtureStyle.controls.volume.h; from: 0; to: 100; stepSize: 1; value: settingsModel.volume; onMoved: settingsModel.volume=Math.round(value); activeFocusOnTab: true }
        Label { x: 24; y: fixtureStyle.boundLabelY; text: "Bound volume: " + settingsModel.volume }
        CheckBox { id: notifications; objectName: "notifications"; x: 24; y: fixtureStyle.controls.notifications.y; width: 500; height: 32; text: "Notifications"; checked: settingsModel.notifications; onToggled: settingsModel.notifications=checked; activeFocusOnTab: true }
        Label { x: 24; y: fixtureStyle.languageLabelY; text: "Language" }
        ComboBox { id: language; objectName: "language"; x: 24; y: fixtureStyle.controls.language.y; width: 500; height: 32; model: ["English", "한국어", "日本語"]; currentIndex: model.indexOf(settingsModel.language); onActivated: settingsModel.language=currentText; activeFocusOnTab: true }
        Label { x: 24; y: fixtureStyle.usernameLabelY; text: "Username" }
        TextField { id: username; objectName: "username"; x: 24; y: fixtureStyle.controls.username.y; width: 500; height: 32; text: settingsModel.username; onTextEdited: settingsModel.username=text; activeFocusOnTab: true; KeyNavigation.tab: darkControl }
        CheckBox { id: darkControl; objectName: "dark"; x: 24; y: fixtureStyle.controls.dark.y; width: 500; height: 32; text: "Dark theme"; checked: settingsModel.dark; onToggled: settingsModel.dark=checked; activeFocusOnTab: true; KeyNavigation.tab: saveButton }
        Button { id: saveButton; objectName: "save"; x: 24; y: fixtureStyle.controls.save.y; width: 120; height: 32; text: "Save"; onClicked: settingsModel.save(); activeFocusOnTab: true }
        Label { objectName: "validationError"; x: 24; y: fixtureStyle.errorLabelY; visible: settingsModel.invalid; text: "Username must contain 1..32 Unicode characters"; color: root.theme.error }
        Label { x: 24; y: fixtureStyle.savedLabelY; text: "Saved: " + settingsModel.saveCount }
    }
    ColumnLayout {
        visible: root.screen !== 0
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16
        ComboBox { model: ["Settings", "Dashboard", "Editor"]; currentIndex: root.screen; onActivated: root.screen=currentIndex }
        RowLayout {
            visible: root.screen === 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            Rectangle {
                visible: root.width >= 900
                Layout.preferredWidth: 220; Layout.fillHeight: true; color: root.surface
                Label { anchors.centerIn: parent; text: "Overview" }
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                Label { text: "Dashboard"; font.pixelSize: 28 }
                ComboBox { model: ["loading","ready","error"]; currentIndex: 1; onActivated: root.loadState=currentText }
                Label { visible: root.loadState !== "ready"; text: root.loadState === "loading" ? "Loading..." : "Connection lost" }
                Button { visible: root.loadState === "error"; text: "Retry"; onClicked: root.loadState="ready" }
                GridLayout {
                    visible: root.loadState === "ready"
                    columns: root.width < 900 ? 1 : 3
                    Repeater {
                        model: ["Projects: 12", "Active jobs: 3", "Completed: 48"]
                        Rectangle { required property string modelData; Layout.fillWidth: true; Layout.preferredHeight: 80; color: root.surface; Label { anchors.centerIn: parent; text: parent.modelData } }
                    }
                }
                Canvas {
                    Layout.fillWidth: true; Layout.preferredHeight: 100
                    onPaint: { const c=getContext("2d"); const a=[12,18,15,28,21,35,31,43]; c.strokeStyle="#74b8ff"; c.lineWidth=2; c.beginPath(); for(let i=0;i<a.length;++i) c.lineTo(i*width/7,height-a[i]*2); c.stroke() }
                }
                ListView {
                    id: list; Layout.fillWidth: true; Layout.preferredHeight: 400; clip: true; model: 100000
                    delegate: ItemDelegate { required property int index; width: list.width; height: 40; text: "Item " + index; highlighted: root.selected===index; onClicked: root.selected=index }
                    ScrollBar.vertical: ScrollBar {}
                }
            }
        }
        SplitView {
            visible: root.screen === 2
            Layout.fillWidth: true; Layout.fillHeight: true
            ColumnLayout {
                SplitView.preferredWidth: 240
                Label { text: "Scene"; font.pixelSize: 24 }
                Repeater { model: ["Camera","Light","Cube"]; Button { required property int index; required property string modelData; text: modelData; onClicked: root.selected=index } }
            }
            ColumnLayout {
                SplitView.fillWidth: true
                Button { text: "Save (Ctrl+S)"; onClicked: ++root.saves }
                Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: root.surface; Label { anchors.centerIn: parent; text: "GPU Viewport (placeholder)" } }
                Label { text: "Console\nProject loaded\nReady" }
            }
            ColumnLayout {
                SplitView.preferredWidth: 300
                Label { text: "Inspector / selection " + root.selected }
                Repeater { model: ["X","Y","Z"]; RowLayout { required property string modelData; Label { text: modelData } SpinBox { from: -100; to: 100 } } }
                Label { text: "Saved: " + root.saves }
            }
        }
        Item { Layout.fillHeight: root.screen===0 }
    }
}
