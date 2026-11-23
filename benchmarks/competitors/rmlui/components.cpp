#include "../common/runtime_components_host.hpp"
#include "../common/runtime_components_gl_frame.hpp"
#include "../common/runtime_animation.hpp"

#include <RmlUi/Core.h>
#include <RmlUi_Renderer_GL2.h>
#include "components_viewport_renderer.hpp"

namespace {
class LayoutRenderer final : public Rml::RenderInterface {
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex>, Rml::Span<const int>) override { return 0; }
    void RenderGeometry(Rml::CompiledGeometryHandle, Rml::Vector2f, Rml::TextureHandle) override {}
    void ReleaseGeometry(Rml::CompiledGeometryHandle) override {}
    Rml::TextureHandle LoadTexture(Rml::Vector2i&, const Rml::String&) override { return 0; }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte>, Rml::Vector2i) override { return 0; }
    void ReleaseTexture(Rml::TextureHandle) override {}
    void EnableScissorRegion(bool) override {}
    void SetScissorRegion(Rml::Rectanglei) override {}
};

class Runtime {
public:
    explicit Runtime(Rml::RenderInterface& renderer) {
        Rml::SetRenderInterface(&renderer);
        if (!Rml::Initialise())
            throw std::runtime_error("RmlUi initialization failed");
    }
    ~Runtime() { Rml::Shutdown(); }
};

class RmlGrid {
    std::unique_ptr<r4::GlCapture> capture_;
    ViewportRenderer render_;
    LayoutRenderer layout_;
    Runtime runtime_;
    Rml::Context* context_ = nullptr;
    Rml::Element* mount_ = nullptr;
    Rml::Element* marker_ = nullptr;
    int first_row_ = -1;

    static std::string document() {
        const auto& spec = r4::grid;
        const auto cell = [&](int width, int columns) {
            return (width - 2 * spec.padding - (columns - 1) * spec.gap) / columns;
        };
        std::ostringstream html;
        html << "<rml><head><style>body{margin:0;font-family:LatoLatin;color:#fff;font-size:16px;}"
             << "#mount{display:block;width:100%;}"
             << "#grid{display:flex;flex-wrap:wrap;align-content:flex-start;box-sizing:border-box;"
             << "width:100%;gap:" << spec.gap << "px;padding:" << spec.padding << "px;}"
             << ".unit{flex-shrink:0;text-align:center;background-color:" << r4::card_color
             << ";line-height:" << spec.cell_height << "px;height:" << spec.cell_height << "px;width:"
             << cell(r4::wide_width, spec.wide_columns) << "px;}"
             << "#grid.narrow .unit{width:" << cell(r4::narrow_width, spec.narrow_columns)
             << "px;}</style></head><body><div id='mount'></div></body></rml>";
        return html.str();
    }

    static std::string animation_document() {
        namespace anim = r4::animation;
        std::ostringstream html;
        html << "<rml><head><style>body{margin:0;}"
             << "#clip{display:block;position:absolute;overflow:hidden;clip:always;left:" << anim::view_left << "px;top:"
             << anim::view_top << "px;width:" << anim::view_width << "px;height:" << anim::view_height << "px;}"
             << "#mount{display:block;position:absolute;top:0;left:0;width:100%;}"
             << ".row{display:block;width:100%;height:" << anim::row_height << "px;}"
             << "#marker{display:block;position:absolute;left:0;top:" << anim::marker_y << "px;width:"
             << anim::marker_size << "px;height:" << anim::marker_size << "px;background-color:white;}"
             << "</style></head><body><div id='clip'><div id='mount'>";
        for (int i = 0; i < anim::page_rows; ++i)
            html << "<div class='row'></div>";
        html << "</div></div><div id='marker'></div></body></rml>";
        return html.str();
    }

public:
    static constexpr std::string_view framework = "rmlui", scope = "live-elements",
                                      variant = "rcss-flex-wrap-viewport-culling",
                                      capture_backend = "rmlui-opengl2-framebuffer";

    explicit RmlGrid(bool capture, bool animation = false)
        : capture_(capture ? std::make_unique<r4::GlCapture>() : nullptr),
          runtime_(capture ? static_cast<Rml::RenderInterface&>(render_) : layout_) {
        if (!animation && !Rml::LoadFontFace(GUI_R4_RML_FONT))
            throw std::runtime_error("RmlUi pinned sample font unavailable");
        context_ = Rml::CreateContext("r4", {animation ? r4::animation::width : r4::wide_width, r4::frame_height});
        if (!context_)
            throw std::runtime_error("RmlUi context initialization failed");
        auto* doc = context_->LoadDocumentFromMemory(animation ? animation_document() : document());
        if (!doc)
            throw std::runtime_error("RmlUi grid document failed");
        mount_ = doc->GetElementById("mount");
        if (!mount_)
            throw std::runtime_error("RmlUi grid mount missing");
        if (animation) {
            marker_ = doc->GetElementById("marker");
            if (!marker_ || mount_->GetNumChildren() != r4::animation::page_rows)
                throw std::runtime_error("ANIM RmlUi native scene differs");
        }
        doc->Show();
    }

    void animate(r4::animation::State state) {
        if (first_row_ != state.first_row()) {
            first_row_ = state.first_row();
            for (int i = 0; i < r4::animation::page_rows; ++i) {
                const auto c = r4::animation::row_color(first_row_ + i);
                const auto rgb = "rgb(" + std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]) + ")";
                if (!mount_->GetChild(i)->SetProperty("background-color", rgb))
                    throw std::runtime_error("ANIM RmlUi row color rejected");
            }
        }
        if (!mount_->SetProperty("top", std::to_string(-state.inset()) + "px") ||
            !marker_->SetProperty("transform", "translateX(" + std::to_string(state.x) + "px)") ||
            !marker_->SetProperty("opacity", std::to_string(state.alpha / 255.0)) || !context_->Update())
            throw std::runtime_error("ANIM RmlUi scene update failed");
    }

    void create(const std::vector<r4::Unit>& units) {
        context_->SetDimensions({r4::wide_width, 900});
        std::ostringstream html;
        html << "<div id='grid'>";
        for (const auto& unit : units)
            html << "<div class='unit' unit-id='" << unit.id << "' revision='" << unit.version
                 << "'>" << unit.label << "</div>";
        html << "</div>";
        mount_->SetInnerRML(html.str());
    }

    void narrow() {
        context_->SetDimensions({r4::narrow_width, 900});
        mount_->GetChild(0)->SetClass("narrow", true);
    }

    void update(const r4::Unit& unit) {
        auto* element = mount_->GetChild(0)->GetChild(unit.id);
        if (!element || element->GetAttribute<int>("unit-id", -1) != unit.id)
            throw std::runtime_error("RmlUi target unit missing");
        element->SetAttribute("revision", unit.version);
        element->SetInnerRML(unit.label);
    }

    void destroy() { mount_->SetInnerRML(""); }

    r4::RgbFrame render_frame(int width, bool measure_gpu = false, r4::RenderMarks* marks = nullptr,
                              r4::GlObservedCalls* calls = nullptr) {
        capture_->begin(width, measure_gpu, calls);
        render_.SetViewport(width, r4::frame_height);
        render_.BeginFrame();
        if (marks)
            marks->prepared = r4::PhaseClock::now();
        const bool rendered = context_->Render();
        render_.EndFrame();
        if (marks)
            marks->drawn = r4::PhaseClock::now();
        if (!rendered)
            throw std::runtime_error("R4 RmlUi render failed");
        auto frame = capture_->readback(width, calls);
        frame.renderer_work = r4::renderer_work_counters;
        return frame;
    }

    void prepare_observation() {
        if (!context_->Update())
            throw std::runtime_error("RmlUi context update failed");
    }

    void observe(r4::Observation& observation) {
        observation.width = context_->GetDimensions().x;
        if (mount_->GetNumChildren() == 0)
            return;
        auto* layout = mount_->GetChild(0);
        if (mount_->GetNumChildren() != 1 || layout->GetId() != "grid")
            throw std::runtime_error("RmlUi unexpected live grid root");
        const auto container = layout->GetBox().GetSize(Rml::BoxArea::Border);
        observation.width = container.x;
        observation.content_height = container.y;
        const auto origin = layout->GetAbsoluteOffset(Rml::BoxArea::Border);
        for (int i = 0; i < layout->GetNumChildren(); ++i) {
            auto* element = layout->GetChild(i);
            const int id = element->GetAttribute<int>("unit-id", -1);
            const auto pos = element->GetAbsoluteOffset(Rml::BoxArea::Border) - origin;
            const auto size = element->GetBox().GetSize(Rml::BoxArea::Border);
            observation.item(id, {pos.x, pos.y, size.x, size.y}, [&] {
                return r4::Unit{id, element->GetAttribute<int>("revision", -1), element->GetInnerRML()};
            });
        }
    }
};
}

int main(int argc, char** argv) {
    const auto entry = r4::PhaseClock::now();
    if (r4::animation::requested(argc, argv))
        return r4::animation::run<RmlGrid>(argc, argv, true, true);
    return r4::check<RmlGrid>(argc, argv, entry);
}
