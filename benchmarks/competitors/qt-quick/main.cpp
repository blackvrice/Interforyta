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
#include "dashboard_state.hpp"
#include "editor_state.hpp"
#include "../common/m1_contract.hpp"
#include "../common/runtime_startup.hpp"
#include "../common/runtime_list.hpp"
#include "../common/runtime_idle.hpp"
#include <QAbstractEventDispatcher>
#include <QFont>
#include <deque>
#include <functional>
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
struct DashboardDriver {
    QQuickWindow* window; DashboardState& state;
    bool m1=false;
    QList<QQuickItem*> visual_items() const {
        QList<QQuickItem*> result{window->contentItem()};
        for(qsizetype i=0;i<result.size();++i) result.append(result[i]->childItems());
        return result;
    }
    QQuickItem* item(const std::string& name) const {
        for(auto* p:visual_items()) if(p->objectName()==QString::fromStdString("dash-"+name)) return p;
        throw std::runtime_error("Missing Qt Dashboard item: "+name);
    }
    experiment::DashboardView dashboard_view() const {
        experiment::DashboardView v; v.width=window->width(); v.height=window->height(); v.count=state.count(); v.selected=state.selected(); v.dark=state.dark();
        v.update_version=state.updateVersion();
        auto* list=item("list");auto lp=list->mapToScene({0,0});v.list_rect={float(lp.x()),float(lp.y()),float(list->width()),float(list->height())};v.scroll_y=list->property("contentY").toFloat();
        v.m1=m1;v.latency_ms=state.latencyMs();v.body_px=item("card-0")->property("font").value<QFont>().pixelSize();
        v.error_text=item("error-label")->property("text").toString().toStdString();
        v.loading=item("loading")->isVisible(); v.ready=item("ready-content")->isVisible(); v.error=item("error-label")->isVisible();
        v.sidebar=item("sidebar")->isVisible(); v.columns=item("cards")->property("columns").toInt();
        if(v.ready) {
            float bottom=0;
            for(int i=0;i<(m1?4:3);++i) {
                v.cards.push_back(item("card-"+std::to_string(i))->property("text").toString().toStdString());
                auto* c=item("component-"+std::to_string(i));auto p=c->mapToScene({0,0});v.card_bounds.push_back({float(p.x()),float(p.y()),float(c->width()),float(c->height())});bottom=std::max(bottom,float(p.y()+c->height()));
                if(c->property("componentKind").toString()=="MetricCard")++v.component_instances;
            }
            auto* chart=item("chart");auto p=chart->mapToScene({0,0});v.chart_bounds={float(p.x()),float(p.y()),float(chart->width()),float(chart->height())};v.medium_px=qRound(v.chart_bounds.y-bottom);
            for(int i=0;i<8;++i) v.chart.push_back(item("point-"+std::to_string(i))->property("sample").toInt());
            for(auto* p:visual_items()) {
                if(!p->objectName().startsWith("dash-row-")) continue;
                bool ok=false; int id=p->objectName().mid(9).toInt(&ok); if(!ok) continue;
                ++v.rows; v.first=v.first<0?id:std::min(v.first,id);
                if(id>v.last) { v.last=id; v.last_label=p->property("rowText").toString().toStdString(); auto pos=p->mapToScene({0,0}); v.last_rect={float(pos.x()),float(pos.y()),float(p->width()),float(p->height())}; }
            }
        }
        return v;
    }
    void pointer(experiment::style::Rect r) { QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,{qRound(r.x+r.w/2),qRound(r.y+r.h/2)}); }
    void dashboard_click(const std::string& name) { auto* p=item(name); auto pos=p->mapToScene({0,0}); pointer({float(pos.x()),float(pos.y()),float(p->width()),float(p->height())}); }
    void dashboard_select_last() { pointer(dashboard_view().last_rect); }
    void dashboard_select_first(){auto r=dashboard_view().list_rect;pointer({r.x,r.y,100,40});}
    void dashboard_resize(int w,int h) { window->resize(w,h); }
    void dashboard_capture(const std::string& path) { if(!window->grabWindow().save(QString::fromStdString(path+".png"))) throw std::runtime_error("Dashboard Qt capture failed"); }
};
struct EditorDriver {
    QQuickWindow* window; EditorState& state;
    std::deque<std::function<void()>> events;
    QList<QQuickItem*> items() const { QList<QQuickItem*> result{window->contentItem()}; for(qsizetype i=0;i<result.size();++i) result.append(result[i]->childItems()); return result; }
    QQuickItem* item(const std::string& name) const { for(auto* p:items()) if(p->objectName()==QString::fromStdString("editor-"+name)) return p; throw std::runtime_error("Missing Qt Editor item: "+name); }
    experiment::style::Rect rect(const std::string& name) const { auto* p=item(name); auto pos=p->mapToScene({0,0}); return {float(pos.x()),float(pos.y()),float(p->width()),float(p->height())}; }
    bool editor_idle() const { return events.empty(); }
    void pump() { if(!events.empty()) { events.front()(); events.pop_front(); } }
    experiment::EditorView editor_view() const {
        experiment::EditorView v; auto& m=state.state; v.width=window->width(); v.height=window->height(); v.saves=m.saves; v.shown_saves=item("saves")->property("text").toString().mid(7).toInt(); v.drops=m.drops; v.dark=m.dark;
        v.selection=m.selection(); v.shown_selection=item("selection")->property("text").toString().toStdString(); v.source=m.source; v.target=m.target; v.parent=m.parent;
        for(int i=0;i<3;++i) { v.panels[i]=rect(i==0?"tree":i==1?"center":"inspector"); v.xyz[i]=item(i==0?"x":i==1?"y":"z")->property("text").toFloat(); }
        v.tree.push_back(item("scene-label")->property("text").toString().toStdString());
        for(auto n:experiment::ef::nodes) v.tree.push_back(item("label-"+std::string(n))->property("text").toString().toStdString());
        for(int i=0;i<2;++i) v.console.push_back(item("console-"+std::to_string(i))->property("text").toString().toStdString());
        v.viewport=item("viewport-label")->property("text").toString().toStdString(); v.model_x=m.selected>=0?m.positions[m.selected][0]:0; return v;
    }
    static QPoint center(experiment::style::Rect r) { return {qRound(r.x+r.w/2),qRound(r.y+r.h/2)}; }
    void editor_click(const std::string& name) { QTest::mouseClick(window,Qt::LeftButton,Qt::NoModifier,center(rect(name))); }
    void editor_select_all() { QTest::keyClick(window,Qt::Key_A,Qt::ControlModifier); }
    void editor_text(const std::string& s) {
        QKeyEvent press(QEvent::KeyPress,Qt::Key_unknown,Qt::NoModifier,QString::fromUtf8(s)); QCoreApplication::sendEvent(window,&press);
        QKeyEvent release(QEvent::KeyRelease,Qt::Key_unknown,Qt::NoModifier,QString::fromUtf8(s)); QCoreApplication::sendEvent(window,&release);
    }
    void editor_shortcut() { QTest::keyClick(window,Qt::Key_S,Qt::ControlModifier); }
    void editor_drag(const std::string& source,const std::string& target) {
        auto a=center(rect(source)),b=target=="outside"?QPoint(550,68):center(rect(target));
        events.push_back([=,this] { QTest::mousePress(window,Qt::LeftButton,Qt::NoModifier,a); });
        for(auto p:{a+QPoint(20,0),(a+b)/2,b}) events.push_back([=,this] { QTest::mouseMove(window,p); });
        events.push_back([=,this] { QTest::mouseRelease(window,Qt::LeftButton,Qt::NoModifier,b); });
    }
    void editor_capture(const std::string& path) { if(!window->grabWindow().save(QString::fromStdString(path+".png"))) throw std::runtime_error("Qt Editor capture failed"); }
};
}
int main(int argc,char** argv) {
    const auto runtime_entry=experiment::RuntimeClock::now();
    const experiment::RuntimeIdleOptions idle_options(argc,argv);
    const bool runtime_idle=idle_options.enabled;
    std::shared_ptr<experiment::RuntimeIdleCounters> idle_counters;
    if(runtime_idle)idle_counters=std::make_shared<experiment::RuntimeIdleCounters>(idle_options,argv[2],"qt-quick");
    const experiment::RuntimeListOptions list_options(argc,argv);
    const bool runtime_list=list_options.enabled;
    const bool runtime_startup=argc>=3&&std::string_view(argv[1])=="--runtime-startup";
    QGuiApplication app(argc,argv);
    QQuickStyle::setStyle("Basic");
    const bool m1_mode=runtime_idle||runtime_list||runtime_startup||(argc>=2&&(std::string_view(argv[1])=="--verify-m1"||std::string_view(argv[1])=="--m1-dashboard"));
    SettingsState state;
    DashboardState dashboard(list_options.count,runtime_list);
    EditorState editor;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("settingsModel",&state);
    auto styling=styleMap();if(m1_mode){for(auto key:{"dark","light"}){auto p=styling[key].toMap();p["accent"]=QColor::fromRgba(experiment::m1_fixture::accent);styling[key]=p;}styling["bodyPx"]=18;}
    engine.rootContext()->setContextProperty("fixtureStyle",styling);
    engine.rootContext()->setContextProperty("dashboardModel",&dashboard);
    engine.rootContext()->setContextProperty("editorModel",&editor);
    QStringList nodes,console;
    for(auto n:experiment::ef::nodes) nodes.push_back(QString::fromUtf8(n.data(),qsizetype(n.size())));
    for(auto n:experiment::ef::console) console.push_back(QString::fromUtf8(n.data(),qsizetype(n.size())));
    engine.rootContext()->setContextProperty("editorFixture",QVariantMap{{"left",experiment::ef::left},{"right",experiment::ef::right},{"nodes",nodes},{"console",console},{"viewport",experiment::ef::viewport}});
    QVariantList chart; QStringList cards;
    for(auto p:experiment::df::chart) chart.push_back(p);
    for(auto p:experiment::df::cards) cards.push_back(QString::fromUtf8(p.data(),qsizetype(p.size())));
    engine.rootContext()->setContextProperty("dashboardFixture",QVariantMap{{"m1",m1_mode},{"medium",m1_mode?20:16},{"bodyPx",m1_mode?18:16},{"breakpoint",experiment::df::breakpoint},{"sidebarWidth",experiment::df::sidebar_width},{"cards",cards},{"chart",chart},{"viewportHeight",experiment::df::viewport_height},{"rowHeight",experiment::df::row_height},{"overscan",experiment::df::overscan},{"error",experiment::df::error}});
    engine.load(QUrl::fromLocalFile(QString::fromUtf8(GUI_QML_SOURCE)));
    if(engine.rootObjects().isEmpty()) return 1;
    auto* root=engine.rootObjects().first();
    const bool smoke=argc>=3 && std::string_view(argv[1])=="--smoke";
    const bool verify=argc>=3 && std::string_view(argv[1])=="--verify-settings";
    const bool verify_dashboard=argc>=3 && std::string_view(argv[1])=="--verify-dashboard";
    const bool verify_editor=argc>=3 && std::string_view(argv[1])=="--verify-editor";
    const bool verify_m1=argc>=3&&std::string_view(argv[1])=="--verify-m1";
    if(m1_mode)root->setProperty("screen",1);
    if(verify_editor || (argc>=2 && std::string_view(argv[1])=="--editor")) root->setProperty("screen",2);
    if(verify_dashboard || (argc>=2 && std::string_view(argv[1])=="--dashboard")) root->setProperty("screen",1);
    std::unique_ptr<experiment::SettingsContract> contract;
    std::unique_ptr<Driver> driver;
    std::unique_ptr<experiment::DashboardContract> dashboard_contract;
    std::unique_ptr<DashboardDriver> dashboard_driver;
    std::unique_ptr<experiment::M1Contract> m1_contract;
    std::unique_ptr<experiment::EditorContract> editor_contract;
    std::unique_ptr<EditorDriver> editor_driver;
    QTimer steps;
    std::unique_ptr<experiment::RuntimeList> list_probe;
    if(runtime_list){
        auto* window=qobject_cast<QQuickWindow*>(root);if(!window)return 1;window->requestActivate();
        dashboard_driver=std::make_unique<DashboardDriver>(DashboardDriver{window,dashboard,true});
        list_probe=std::make_unique<experiment::RuntimeList>(argv[2],"qt-quick",list_options);
        QObject::connect(&steps,&QTimer::timeout,&app,[&]{try{list_probe->advance(*dashboard_driver);if(list_probe->complete){steps.stop();app.exit(0);}}catch(const std::exception& e){std::cerr<<e.what()<<'\n';steps.stop();app.exit(1);}});
        steps.start(16);
    }
    std::unique_ptr<experiment::RuntimeStartup> runtime_probe;
    if(runtime_startup||runtime_idle){
        auto* window=qobject_cast<QQuickWindow*>(root);if(!window)return 1;
        window->requestActivate();
        dashboard_driver=std::make_unique<DashboardDriver>(DashboardDriver{window,dashboard,true});
        runtime_probe=std::make_unique<experiment::RuntimeStartup>(runtime_entry,argv[2],"qt-quick");
        if(runtime_idle){
            QObject::connect(window,&QQuickWindow::frameSwapped,window,[idle_counters]{idle_counters->render();},Qt::DirectConnection);
            if(auto* dispatcher=QAbstractEventDispatcher::instance()){
                idle_counters->data->awake_supported=1;
                QObject::connect(dispatcher,&QAbstractEventDispatcher::awake,dispatcher,[idle_counters]{idle_counters->gui_awake();},Qt::DirectConnection);
            }
        }
        QObject::connect(&steps,&QTimer::timeout,&app,[&]{
            try{runtime_probe->advance(*dashboard_driver);if(runtime_probe->complete){steps.stop();if(runtime_idle)idle_counters->ready();else app.exit(0);}}
            catch(const std::exception& e){std::cerr<<e.what()<<'\n';steps.stop();app.exit(1);}
        });
        steps.start(16);
    }
    if(verify || verify_dashboard || verify_editor || verify_m1) {
        auto* window=qobject_cast<QQuickWindow*>(root); if(!window) return 1;
        window->requestActivate();
        if(verify) { contract=std::make_unique<experiment::SettingsContract>(argv[2],"qt-quick"); driver=std::make_unique<Driver>(Driver{window,state}); }
        else if(verify_dashboard||verify_m1) { if(verify_m1)m1_contract=std::make_unique<experiment::M1Contract>(argv[2],"qt-quick");else dashboard_contract=std::make_unique<experiment::DashboardContract>(argv[2],"qt-quick","native Qt ListView; actual delegate objects including cache"); dashboard_driver=std::make_unique<DashboardDriver>(DashboardDriver{window,dashboard,m1_mode}); }
        else { editor_contract=std::make_unique<experiment::EditorContract>(argv[2],"qt-quick","native QML Drag/DropArea with pointer gestures"); editor_driver=std::make_unique<EditorDriver>(EditorDriver{window,editor,{}}); }
        QObject::connect(&steps,&QTimer::timeout,&app,[&] {
            try { if(verify) contract->advance(*driver); else if(verify_m1)m1_contract->advance(*dashboard_driver);else if(verify_dashboard) dashboard_contract->advance(*dashboard_driver); else { editor_driver->pump(); editor_contract->advance(*editor_driver); } if(verify?contract->complete:verify_m1?m1_contract->complete:verify_dashboard?dashboard_contract->complete:editor_contract->complete) { steps.stop(); app.exit(0); } }
            catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; steps.stop(); app.exit(1); }
        });
        QTimer::singleShot(250,&app,[&] { steps.start(40); });
        QTimer::singleShot(10000,&app,[&] { app.exit(4); });
    }
    if(argc>3&&!runtime_list&&!runtime_idle) root->setProperty("screen",QString::fromUtf8(argv[3]).toInt());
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
    if(runtime_idle)idle_counters->finish(runtime_probe&&runtime_probe->complete&&result==0);
    return (runtime_idle&&(!runtime_probe||!runtime_probe->complete)) || (runtime_list&&!list_probe->complete) || (runtime_startup&&!runtime_probe->complete) || (verify && !contract->complete) || (verify_dashboard && !dashboard_contract->complete) || (verify_editor && !editor_contract->complete) || (verify_m1&&!m1_contract->complete) ? 1 : result;
}
