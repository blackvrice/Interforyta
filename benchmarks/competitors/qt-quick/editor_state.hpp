#pragma once
#include <QObject>
#include <QString>
#include "../common/editor_contract.hpp"

class EditorState : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString selection READ selection NOTIFY changed)
    Q_PROPERTY(QString x READ x WRITE setX NOTIFY changed)
    Q_PROPERTY(QString y READ y WRITE setY NOTIFY changed)
    Q_PROPERTY(QString z READ z WRITE setZ NOTIFY changed)
    Q_PROPERTY(int saves READ saves NOTIFY changed)
    Q_PROPERTY(int drops READ drops NOTIFY changed)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
public:
    experiment::EditorData state;
    QString selection() const { return QString::fromStdString(state.selection()); }
    QString axis(int i) const { return state.selected<0?QString{}:QString::fromStdString(experiment::number(state.positions[state.selected][i])); }
    QString x() const { return axis(0); } QString y() const { return axis(1); } QString z() const { return axis(2); }
    void setX(QString v) { state.edit(0,v.toStdString()); emit changed(); }
    void setY(QString v) { state.edit(1,v.toStdString()); emit changed(); }
    void setZ(QString v) { state.edit(2,v.toStdString()); emit changed(); }
    int saves() const { return state.saves; } int drops() const { return state.drops; }
    bool dark() const { return state.dark; }
    void setDark(bool v) { state.dark=v; emit changed(); }
    Q_INVOKABLE void selectNode(int id) { if(id>=0 && id<3) { state.selected=id; emit changed(); } }
    Q_INVOKABLE void save() { ++state.saves; emit changed(); }
    Q_INVOKABLE bool dropNode(int id,QString target) { bool ok=state.drop(id,target.toStdString()); if(ok) emit changed(); return ok; }
signals:
    void changed();
};
