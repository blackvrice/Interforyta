#pragma once
#include <QAbstractListModel>
#include "../common/dashboard_contract.hpp"

class DashboardState : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY changed)
    Q_PROPERTY(int selected READ selected NOTIFY changed)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(int count READ count CONSTANT)
    Q_PROPERTY(int latencyMs READ latencyMs NOTIFY changed)
public:
    explicit DashboardState(int count=experiment::df::count,bool versioned=false) {data_.logical_count=count;data_.versioned_updates=versioned;}
    int updateVersion() const {return data_.update_version;}
    int count() const { return rowCount(); }
    int latencyMs() const { return latency_; }
    Q_INVOKABLE void updateLatency() { latency_=42; emit changed(); }
    int rowCount(const QModelIndex& parent={}) const override { return parent.isValid()?0:data_.logical_count; }
    QVariant data(const QModelIndex& index,int role) const override {
        if(!index.isValid() || index.row()<0 || index.row()>=rowCount()) return {};
        if(role==Qt::UserRole+1) return QString::fromStdString(data_.label(index.row()));
        if(role==Qt::UserRole+2) return index.row();
        return {};
    }
    QHash<int,QByteArray> roleNames() const override { return {{Qt::UserRole+1,"rowText"},{Qt::UserRole+2,"rowId"}}; }
    QString state() const { return QString::fromStdString(data_.state); }
    void setState(QString v) { data_.state=v.toStdString(); emit changed(); }
    int selected() const { return data_.selected; }
    bool dark() const { return data_.dark; }
    void setDark(bool v) { data_.dark=v; emit changed(); }
    Q_INVOKABLE void selectRow(int id) { if(id>=0 && id<rowCount()) { data_.selected=id; emit changed(); } }
    Q_INVOKABLE void updateSelected() {
        if(data_.selected<0) return;
        data_.update(); auto i=index(data_.selected); emit dataChanged(i,i,{Qt::UserRole+1}); emit changed();
    }
signals:
    void changed();
private:
    experiment::DashboardData data_;
    int latency_=24;
};
