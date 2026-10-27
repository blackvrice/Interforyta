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
    property bool dark: true
    property int saves: 0
    property bool invalid: false
    property int selected: -1
    property string loadState: "ready"
    readonly property color ink: dark ? "#eef2f9" : "#182235"
    readonly property color surface: dark ? "#222938" : "#ffffff"
    color: dark ? "#151922" : "#f3f6fb"
    palette.windowText: ink
    palette.text: ink
    palette.buttonText: ink
    palette.button: surface
    palette.base: surface
    palette.highlight: dark ? "#74b8ff" : "#256bc4"
    font.family: "Malgun Gothic"
    font.pixelSize: 16
    function codepoints(s) {
        let n = 0
        for (let i=0; i<s.length; ++i) {
            const c = s.charCodeAt(i)
            if (c>=0xD800 && c<=0xDBFF && i+1<s.length) ++i
            ++n
        }
        return n
    }
    function save() {
        const n = codepoints(username.text)
        invalid = n < 1 || n > 32
        if (!invalid) ++saves
    }
    function runFixture() {
        if (screen !== 0) return true // screen presence only; no Editor/List interaction claim
        volume.value = 75
        notifications.checked = false
        language.currentIndex = 1
        username.text = ""
        saveButton.clicked()
        if (!invalid || saves !== 0) return false
        username.text = "홍길동"
        dark = false
        saveButton.clicked()
        return saves === 1 && !invalid && volume.value === 75 && language.currentText === "한국어"
    }
    Shortcut { sequence: "Ctrl+S"; onActivated: ++root.saves }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16
        ComboBox { model: ["Settings", "Dashboard", "Editor"]; currentIndex: root.screen; onActivated: root.screen=currentIndex }
        ColumnLayout {
            visible: root.screen === 0
            Layout.fillWidth: true
            spacing: 16
            Label { text: "Settings"; font.pixelSize: 28 }
            Slider { id: volume; from: 0; to: 100; value: 50; stepSize: 1; Layout.preferredWidth: 500 }
            Label { text: "Bound volume: " + volume.value }
            CheckBox { id: notifications; text: "Notifications"; checked: true }
            ComboBox { id: language; model: ["English", "한국어", "日本語"] }
            TextField { id: username; text: "Guest"; placeholderText: "Username"; Layout.preferredWidth: 500 }
            CheckBox { text: "Dark theme"; checked: root.dark; onClicked: root.dark=checked }
            Button { id: saveButton; text: "Save"; onClicked: root.save() }
            Label { visible: root.invalid; text: "Username must contain 1..32 Unicode characters"; color: "#ff8181" }
            Label { text: "Saved: " + root.saves }
        }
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
