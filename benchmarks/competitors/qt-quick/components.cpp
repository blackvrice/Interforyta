#include "../common/runtime_components_host.hpp"
#include "../common/runtime_animation.hpp"

#include <QAbstractListModel>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>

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
    QImage frame_;
    std::unique_ptr<QQuickRenderControl> render_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> root_;
    QQuickItem* grid_ = nullptr;

public:
    static constexpr std::string_view framework = "qt-quick", scope = "live-items",
                                      variant = "qml-grid-repeater-no-window",
                                      capture_backend = "qt-quick-software-paint-device";

    explicit QtGrid(bool capture, bool animation = false) {
        if (capture) {
            QQuickWindow::setSceneGraphBackend(QStringLiteral("software"));
            render_ = std::make_unique<QQuickRenderControl>();
            window_ = std::make_unique<QQuickWindow>(render_.get());
            window_->setColor(QColor(r4::canvas_color));
        }
        const auto& spec = r4::grid;
        QQmlComponent component(&engine_, QUrl(animation ? "qrc:/r4/animation.qml" : "qrc:/r4/components.qml"));
        root_.reset(animation ? component.create() : component.createWithInitialProperties({
            {"units", QVariant::fromValue(&model_)}, {"width", r4::wide_width},
            {"breakpoint", spec.breakpoint}, {"wideColumns", spec.wide_columns},
            {"narrowColumns", spec.narrow_columns}, {"inset", spec.padding},
            {"gap", spec.gap}, {"cellHeight", spec.cell_height},
        }));
        grid_ = qobject_cast<QQuickItem*>(root_.get());
        if (!grid_)
            throw std::runtime_error(component.errorString().toStdString());
        if (window_)
            grid_->setParentItem(window_->contentItem());
    }

    void animate(r4::animation::State state) {
        grid_->setProperty("firstRow", state.first_row());
        grid_->setProperty("inset", state.inset());
        grid_->setProperty("markerX", state.x);
        grid_->setProperty("markerOpacity", state.alpha / 255.0);
    }

    void create(const std::vector<r4::Unit>& units) {
        grid_->setWidth(r4::wide_width);
        model_.replace(units);
    }
    void narrow() { grid_->setWidth(r4::narrow_width); }
    void update(const r4::Unit& unit) { model_.update(unit); }
    void destroy() { model_.replace({}); }

    r4::RgbFrame render_frame(int width, bool = false, r4::RenderMarks* marks = nullptr, r4::GlObservedCalls* = nullptr) {
        if (window_->isVisible() || window_->rendererInterface()->graphicsApi() != QSGRendererInterface::Software)
            throw std::runtime_error("R4 Qt capture requires the hidden software scene graph");
        if (frame_.width() != width) {
            frame_ = QImage(width, r4::frame_height, QImage::Format_RGB32);
            frame_.fill(Qt::magenta);
            window_->resize(width, r4::frame_height);
            window_->setRenderTarget(QQuickRenderTarget::fromPaintDevice(&frame_));
        }
        render_->polishItems();
        render_->sync();
        if (marks)
            marks->prepared = r4::PhaseClock::now();
        render_->render();
        if (marks)
            marks->drawn = r4::PhaseClock::now();
        const auto rgb = frame_.convertToFormat(QImage::Format_RGB888);
        return r4::copy_rgb_frame(width, rgb.constBits(), rgb.bytesPerLine());
    }

    void prepare_observation() {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (!QMetaObject::invokeMethod(grid_, "forceLayout"))
            throw std::runtime_error("Qt Grid.forceLayout is unavailable");
    }

    void observe(r4::Observation& observation) {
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
    const auto entry = r4::PhaseClock::now();
    const bool animation = r4::animation::requested(argc, argv);
#ifdef _WIN32
    // Use the Windows font database for the hidden render-control scene.
    const auto mode = r4::mode_for(argc, argv);
    qputenv("QT_QPA_PLATFORM", animation || (mode != r4::Mode::headless && mode != r4::Mode::invalid) ? "windows" : "offscreen");
#else
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    QGuiApplication app(argc, argv);
    if (animation)
        return r4::animation::run<QtGrid>(argc, argv, true, true);
    return r4::check<QtGrid>(argc, argv, entry);
}
