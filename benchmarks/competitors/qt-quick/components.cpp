#include "../common/runtime_components_host.hpp"

#include <QAbstractListModel>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>

namespace {
class Model : public QAbstractListModel {
    enum Role { Id = Qt::UserRole + 1, Version, Label };
    std::vector<r4::Unit> units_;

public:
    int rowCount(const QModelIndex& parent) const override {
        return parent.isValid() ? 0 : static_cast<int>(units_.size());
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount({}))
            return {};
        const auto& unit = units_[index.row()];
        switch (role) {
        case Id: return unit.id;
        case Version: return unit.version;
        case Label: return QString::fromStdString(unit.label);
        default: return {};
        }
    }

    QHash<int, QByteArray> roleNames() const override {
        return {{Id, "unitId"}, {Version, "unitVersion"}, {Label, "unitLabel"}};
    }

    void replace(std::vector<r4::Unit> units) {
        beginResetModel();
        units_.swap(units);
        endResetModel();
    }

    void update(const r4::Unit& unit) {
        units_.at(unit.id) = unit;
        const auto row = index(unit.id);
        emit dataChanged(row, row, {Version, Label});
    }
};

class QtGrid {
    Model model_;
    QQmlEngine engine_;
    std::unique_ptr<QObject> root_;
    QQuickItem* grid_ = nullptr;

public:
    static constexpr std::string_view framework = "qt-quick", scope = "live-items",
                                      variant = "qml-grid-repeater-no-window";

    QtGrid() {
        const auto& spec = r4::grid;
        QQmlComponent component(&engine_, QUrl("qrc:/r4/components.qml"));
        root_.reset(component.createWithInitialProperties({
            {"units", QVariant::fromValue(&model_)}, {"width", r4::wide_width},
            {"breakpoint", spec.breakpoint}, {"wideColumns", spec.wide_columns},
            {"narrowColumns", spec.narrow_columns}, {"inset", spec.padding},
            {"gap", spec.gap}, {"cellHeight", spec.cell_height},
        }));
        grid_ = qobject_cast<QQuickItem*>(root_.get());
        if (!grid_)
            throw std::runtime_error(component.errorString().toStdString());
    }

    void create(const std::vector<r4::Unit>& units) {
        grid_->setWidth(r4::wide_width);
        model_.replace(units);
    }
    void narrow() { grid_->setWidth(r4::narrow_width); }
    void update(const r4::Unit& unit) { model_.update(unit); }
    void destroy() { model_.replace({}); }

    void observe(r4::Observation& observation) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (!QMetaObject::invokeMethod(grid_, "forceLayout"))
            throw std::runtime_error("Qt Grid.forceLayout is unavailable");
        observation.width = grid_->width();
        observation.content_height = grid_->implicitHeight();
        for (auto* item : grid_->childItems()) {
            if (item->objectName() != QStringLiteral("r4-unit"))
                continue;
            bool valid_id = false;
            const int id = item->property("unitId").toInt(&valid_id);
            if (!valid_id)
                throw std::runtime_error("Qt delegate has no valid unitId");
            observation.item(id, {item->x(), item->y(), item->width(), item->height()}, [&] {
                bool valid_version = false;
                const int version = item->property("unitVersion").toInt(&valid_version);
                if (!valid_version)
                    throw std::runtime_error("Qt delegate has no valid unitVersion");
                return r4::Unit{id, version,
                                item->property("displayedLabel").toString().toStdString()};
            });
        }
    }
};
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    return r4::check<QtGrid>(argc, argv);
}
