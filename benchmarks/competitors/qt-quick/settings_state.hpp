#pragma once
#include <QObject>
#include <QString>
#include "../common/settings_contract.hpp"

class SettingsState : public QObject {
    Q_OBJECT
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY changed)
    Q_PROPERTY(bool notifications READ notifications WRITE setNotifications NOTIFY changed)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY changed)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY changed)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(int saveCount READ saveCount NOTIFY changed)
    Q_PROPERTY(bool invalid READ invalid NOTIFY changed)
public:
    experiment::Model state=graphics_ui::research::fixture_case::initial();
    bool rejected=false;
    int volume() const { return state.volume; }
    bool notifications() const { return state.notifications; }
    QString language() const { return QString::fromUtf8(state.language); }
    QString username() const { return QString::fromUtf8(state.username); }
    bool dark() const { return state.dark; }
    int saveCount() const { return state.save_count; }
    bool invalid() const { return rejected; }
    void setVolume(int v) { if(state.volume!=v) { state.volume=v; emit changed(); } }
    void setNotifications(bool v) { if(state.notifications!=v) { state.notifications=v; emit changed(); } }
    void setLanguage(QString v) { if(language()!=v) { state.language=v.toUtf8().toStdString(); emit changed(); } }
    void setUsername(QString v) { if(username()!=v) { state.username=v.toUtf8().toStdString(); emit changed(); } }
    void setDark(bool v) { if(state.dark!=v) { state.dark=v; emit changed(); } }
    void load(experiment::Model v) { state=std::move(v); rejected=false; emit changed(); }
    Q_INVOKABLE void save() { rejected=!state.save(); emit changed(); }
signals:
    void changed();
};
