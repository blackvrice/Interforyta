#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QTimer>
#include <QImage>
#include <QVariant>
#include <QQmlContext>
#include <QQuickItem>
#include <QTest>
#include <QKeyEvent>
#include "settings_state.hpp"
#include <iostream>
namespace {
QVariantMap rectMap(experiment::style::Rect r) { return {{"x",r.x},{"y",r.y},{"w",r.w},{"h",r.h}}; }
QVariantMap paletteMap(experiment::style::Palette p) {
    return {{"background",QColor::fromRgba(p.background)},{"surface",QColor::fromRgba(p.surface)},
        {"text",QColor::fromRgba(p.text)},{"accent",QColor::fromRgba(p.accent)},{"error",QColor::fromRgba(p.error)}};
}
QVariantMap styleMap() {
    using namespace experiment;
    QVariantMap controls; for(int i=0;i<6;++i) controls[names[i]]=rectMap(reference[i]);
    return {{"dark",paletteMap(style::dark_palette)},{"light",paletteMap(style::light_palette)},{"panel",rectMap(style::panel)},
        {"controls",controls},{"fontFamily",style::font_family},{"bodyPx",style::body_px},{"headingPx",style::heading_px},
        {"volumeLabelY",style::volume_y},{"boundLabelY",style::bound_y},{"languageLabelY",style::language_y},
        {"usernameLabelY",style::username_y},{"errorLabelY",style::error_y},{"savedLabelY",style::saved_y}};
}
struct Driver {
    QQuickWindow* window; SettingsState& state;
    QQuickItem* item(experiment::Control c) const {
        auto* result=window->findChild<QQuickItem*>(experiment::names[static_cast<int>(c)]);
        if(!result) throw std::runtime_error("Missing Qt control"); return result;
    }
    experiment::Model model() const { return state.state; }
    void set_model(experiment::Model m) { state.load(std::move(m)); }
    experiment::Model view() const {
        using experiment::Control; auto m=model();
        m.volume=item(Control::volume)->property("value").toInt();
        m.notifications=item(Control::notifications)->property("checked").toBool();
        m.language=item(Control::language)->property("currentText").toString().toUtf8().toStdString();
        m.username=item(Control::username)->property("text").toString().toUtf8().toStdString();
        m.dark=item(Control::dark)->property("checked").toBool(); return m;
    }
    experiment::style::Rect rect(experiment::Control c) const {
        auto* i=item(c); auto p=i->mapToScene({0,0}); return {float(p.x()),float(p.y()),float(i->width()),float(i->height())};
    }
    void click(experiment::Control c) {
        auto r=rect(c); const bool toggle=c==experiment::Control::notifications||c==experiment::Control::dark;
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,QPoint(qRound(r.x+(toggle?10:r.w/2)),qRound(r.y+r.h/2)));
    }
    void slider(int value) {
        auto* s=item(experiment::Control::volume); auto r=rect(experiment::Control::volume);
        auto* handle=qvariant_cast<QQuickItem*>(s->property("handle"));
        if(!handle) throw std::runtime_error("Missing Qt slider handle");
        double available=s->property("availableWidth").toDouble(), padding=s->property("leftPadding").toDouble();
        QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,QPoint(qRound(r.x+padding+handle->width()/2+(available-handle->width())*value/100.),qRound(r.y+r.h/2)));
    }
    void key(experiment::Key key) {
        using experiment::Key;
        if(key==Key::select_all) { QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier); return; }
        int qt=key==Key::down?Qt::Key_Down:key==Key::enter?Qt::Key_Return:key==Key::tab?Qt::Key_Tab:key==Key::space?Qt::Key_Space:Qt::Key_Backspace;
        QTest::keyClick(window,static_cast<Qt::Key>(qt));
    }
    void text(const std::string& text) {
        QKeyEvent press(QEvent::KeyPress,Qt::Key_unknown,Qt::NoModifier,QString::fromUtf8(text));
        QCoreApplication::sendEvent(window,&press);
        QKeyEvent release(QEvent::KeyRelease,Qt::Key_unknown,Qt::NoModifier,QString::fromUtf8(text));
        QCoreApplication::sendEvent(window,&release);
    }
    bool focused(experiment::Control c) const { return item(c)->hasActiveFocus(); }
    bool invalid() const { return state.rejected && window->findChild<QQuickItem*>("validationError")->isVisible(); }
    void capture(const std::string& path) {
        if(!window->grabWindow().save(QString::fromStdString(path+".png"))) throw std::runtime_error("Qt capture failed");
    }
};
}
int main(int argc,char** argv) {
    QGuiApplication app(argc,argv);
    QQuickStyle::setStyle("Basic");
    SettingsState state;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("settingsModel",&state);
    engine.rootContext()->setContextProperty("fixtureStyle",styleMap());
    engine.load(QUrl::fromLocalFile(QString::fromUtf8(GUI_QML_SOURCE)));
    if(engine.rootObjects().isEmpty()) return 1;
    auto* root=engine.rootObjects().first();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    std::unique_ptr<experiment::SettingsContract> contract;
    std::unique_ptr<Driver> driver;
    QTimer steps;
    if(verify) {
        auto* window=qobject_cast<QQuickWindow*>(root); if(!window) return 1;
        window->requestActivate();
        contract=std::make_unique<experiment::SettingsContract>(argv[2],"qt-quick");
        driver=std::make_unique<Driver>(Driver{window,state});
        QObject::connect(&steps,&QTimer::timeout,&app,[&] {
            try { contract->advance(*driver); if(contract->complete) { steps.stop(); app.exit(0); } }
            catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; steps.stop(); app.exit(1); }
        });
        QTimer::singleShot(250,&app,[&] { steps.start(40); });
        QTimer::singleShot(10000,&app,[&] { app.exit(4); });
    }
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
    int result=app.exec();
    return verify && !contract->complete ? 1 : result;
}
