#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>

#include <iostream>
#include <memory>
#include <string_view>

int main(int argc, char** argv) {
    QGuiApplication application(argc, argv);
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nItem { property int buildProbe: 23 }", QUrl());
    std::unique_ptr<QObject> object(component.create());
    if (!qobject_cast<QQuickItem*>(object.get()) || object->property("buildProbe").toInt() != 23 ||
        std::string_view(qVersion()) != GUI_EXPECTED_VERSION) {
        std::cerr << component.errorString().toStdString() << '\n';
        return 1;
    }
    std::cout << "Qt Quick " << qVersion() << " loaded a QtQuick Item without a window\n";
}
