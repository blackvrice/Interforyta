#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QTimer>
#include <QImage>
#include <QVariant>
#include <iostream>
int main(int argc,char** argv) {
    QGuiApplication app(argc,argv);
    QQuickStyle::setStyle("Basic");
    QQmlApplicationEngine engine;
    engine.load(QUrl::fromLocalFile(QString::fromUtf8(GUI_QML_SOURCE)));
    if(engine.rootObjects().isEmpty()) return 1;
    auto* root=engine.rootObjects().first();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    if(argc>3) root->setProperty("screen",QString::fromUtf8(argv[3]).toInt());
    if(smoke) {
        QTimer::singleShot(200,&app,[&] {
            QVariant pass;
            if(!QMetaObject::invokeMethod(root,"runFixture",Q_RETURN_ARG(QVariant,pass)) || !pass.toBool()) app.exit(2);
        });
        QTimer::singleShot(700,&app,[&] {
            auto* window=qobject_cast<QQuickWindow*>(root);
            if(!window || !window->grabWindow().save(QString::fromUtf8(argv[2]))) { app.exit(3); return; }
            std::cout << "{\"ui_fixture\":true,\"injection\":\"QML properties and clicked signal\",\"os_ime_tested\":false,\"gpu_ms\":null}\n";
            app.exit(0);
        });
        QTimer::singleShot(10000,&app,[&] { app.exit(4); });
    }
    return app.exec();
}
