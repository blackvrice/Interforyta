#include "../common/runtime_components_host.hpp"
#include "../common/runtime_animation.hpp"

#include <slint-platform.h>
#include <exception>
#include "components.h"

namespace {
class MemoryWindow final : public slint::platform::WindowAdapter {
    slint::PhysicalSize size_{{r4::wide_width, 900}};
    slint::platform::SoftwareRenderer renderer_{
        slint::platform::SoftwareRenderer::RepaintBufferType::NewBuffer};

    slint::PhysicalSize size() override { return size_; }
    void set_size(slint::PhysicalSize size) override { size_ = size; }
    slint::platform::AbstractRenderer& renderer() override { return renderer_; }

public:
    // The R4 process constructs exactly one Slint window adapter.
    inline static MemoryWindow* active = nullptr;
    MemoryWindow() { active = this; }
    ~MemoryWindow() override { active = nullptr; }

    r4::RgbFrame render_frame(int width, r4::RenderMarks* marks) {
        size_ = slint::PhysicalSize({static_cast<std::uint32_t>(width), r4::frame_height});
        window().dispatch_resize_event(slint::LogicalSize({static_cast<float>(width), r4::frame_height}));
        std::vector<slint::Rgb8Pixel> pixels(static_cast<std::size_t>(width) * r4::frame_height,
                                            {255, 0, 255});
        if (marks)
            marks->prepared = r4::PhaseClock::now();
        renderer_.render(pixels, width);
        if (marks)
            marks->drawn = r4::PhaseClock::now();
        static_assert(sizeof(slint::Rgb8Pixel) == 3);
        return r4::copy_rgb_frame(width, reinterpret_cast<const unsigned char*>(pixels.data()), width * 3);
    }
};

class MemoryPlatform final : public slint::platform::Platform {
    std::unique_ptr<slint::platform::WindowAdapter> create_window_adapter() override {
        return std::make_unique<MemoryWindow>();
    }
};

// The pinned Slint package disables the experimental C++ ElementHandle API.
// Read the generated live tree and its accessible properties through its pinned vtable.
class TreeObservation {
    using Tree = vtable::VRc<slint::private_api::ItemTreeVTable>;
    using Property = slint::cbindgen_private::AccessibleStringProperty;
    using Visitor = slint::private_api::ItemVisitorRefMut;
    using Result = slint::cbindgen_private::VisitChildrenResult;
    static constexpr Result next = slint::cbindgen_private::VisitChildrenResult_CONTINUE;
    r4::Observation& observation_;
    double inset_;
    std::exception_ptr failure_;

    static std::string property(const Tree& tree, unsigned index, Property name) {
        slint::SharedString value;
        if (!tree.vtable()->accessible_string_property(tree.borrow(), index, name, &value))
            return {};
        return std::string(std::string_view(value));
    }

    static Result visit(Visitor visitor, const Tree* tree, unsigned index, slint::private_api::ItemRef) {
        auto& self = *static_cast<TreeObservation*>(visitor.instance);
        try {
            const auto description = property(*tree, index, Property::Description);
            constexpr std::string_view prefix = "r4-unit:";
            if (description.starts_with(prefix)) {
                const auto rect = tree->vtable()->item_geometry(tree->borrow(), index);
                const int id = r4::read_integer(std::string_view(description).substr(prefix.size()));
                self.observation_.content_height = std::max(self.observation_.content_height,
                    static_cast<double>(rect.y) + rect.height + self.inset_);
                self.observation_.item(id, {rect.x, rect.y, rect.width, rect.height}, [&] {
                    return r4::Unit{id, r4::read_integer(property(*tree, index, Property::Value)),
                                    property(*tree, index, Property::Label)};
                });
            }
            return next;
        } catch (...) {
            self.failure_ = std::current_exception();
            return index;
        }
    }

public:
    TreeObservation(const slint::ComponentHandle<R4Grid>& grid, r4::Observation& observation)
        : observation_(observation), inset_(grid->get_inset()) {
        static const slint::cbindgen_private::ItemVisitorVTable vtable{visit, [](Visitor) {}};
        const auto tree = grid.into_dyn();
        tree.vtable()->visit_children_item(tree.borrow(), 0,
            slint::cbindgen_private::TraversalOrder::BackToFront, {&vtable, this});
        if (failure_)
            std::rethrow_exception(failure_);
    }
};

class SlintGrid {
    slint::ComponentHandle<R4Grid> grid_ = R4Grid::create();
    std::shared_ptr<slint::VectorModel<R4Unit>> units_;

    static R4Unit native_unit(const r4::Unit& unit) {
        return {unit.id, unit.version, slint::SharedString(unit.label)};
    }

public:
    static constexpr std::string_view framework = "slint", scope = "live-components",
                                      variant = "manual-grid-slint-live-repeaters-viewport-captions",
                                      capture_backend = "slint-software-rgb8";

    explicit SlintGrid(bool capture) {
        const auto& spec = r4::grid;
        grid_->set_breakpoint(static_cast<float>(spec.breakpoint));
        grid_->set_wide_columns(spec.wide_columns);
        grid_->set_narrow_columns(spec.narrow_columns);
        grid_->set_inset(static_cast<float>(spec.padding));
        grid_->set_gap(static_cast<float>(spec.gap));
        grid_->set_cell_height(static_cast<float>(spec.cell_height));
        if (capture)
            grid_->show();
    }

    void create(const std::vector<r4::Unit>& units) {
        std::vector<R4Unit> native;
        native.reserve(units.size());
        for (const auto& unit : units)
            native.push_back(native_unit(unit));
        units_ = std::make_shared<slint::VectorModel<R4Unit>>(std::move(native));
        grid_->set_canvas_width(r4::wide_width);
        grid_->set_units(units_);
    }
    void narrow() { grid_->set_canvas_width(r4::narrow_width); }
    void update(const r4::Unit& unit) { units_->set_row_data(unit.id, native_unit(unit)); }
    void destroy() {
        grid_->set_units({});
        units_.reset();
    }

    void observe(r4::Observation& observation) {
        observation.width = grid_->get_measured_width();
        TreeObservation live_tree(grid_, observation);
    }

    r4::RgbFrame render_frame(int width, bool = false, r4::RenderMarks* marks = nullptr, r4::GlObservedCalls* = nullptr) {
        if (!MemoryWindow::active)
            throw std::runtime_error("R4 Slint memory window unavailable");
        return MemoryWindow::active->render_frame(width, marks);
    }
};

class SlintAnimation {
    slint::ComponentHandle<R4Animation> scene_ = R4Animation::create();

public:
    static constexpr auto framework = SlintGrid::framework;
    static constexpr auto capture_backend = SlintGrid::capture_backend;

    SlintAnimation() { scene_->show(); }

    void animate(r4::animation::State state) {
        scene_->set_first_row(state.first_row());
        scene_->set_scroll_inset(static_cast<float>(state.inset()));
        scene_->set_marker_x(static_cast<float>(state.x));
        scene_->set_marker_opacity(state.alpha / 255.f);
    }

    r4::RgbFrame render_frame(int width) {
        if (!MemoryWindow::active)
            throw std::runtime_error("ANIM Slint memory window unavailable");
        return MemoryWindow::active->render_frame(width, nullptr);
    }
};
}

int main(int argc, char** argv) {
    const auto entry = r4::PhaseClock::now();
    slint::platform::set_platform(std::make_unique<MemoryPlatform>());
    if (r4::animation::requested(argc, argv))
        return r4::animation::run<SlintAnimation>(argc, argv);
    return r4::check<SlintGrid>(argc, argv, entry);
}
