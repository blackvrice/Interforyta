#include "../common/runtime_components_host.hpp"
#include "../common/runtime_components_gl_frame.hpp"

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

public:
    static constexpr std::string_view framework = "rmlui", scope = "live-elements",
                                      variant = "rcss-flex-wrap-viewport-culling",
                                      capture_backend = "rmlui-opengl2-framebuffer";

    explicit RmlGrid(bool capture)
        : capture_(capture ? std::make_unique<r4::GlCapture>() : nullptr),
          runtime_(capture ? static_cast<Rml::RenderInterface&>(render_) : layout_) {
        if (!Rml::LoadFontFace(GUI_R4_RML_FONT))
            throw std::runtime_error("RmlUi pinned sample font unavailable");
        context_ = Rml::CreateContext("r4", {r4::wide_width, 900});
        if (!context_)
            throw std::runtime_error("RmlUi context initialization failed");
        auto* doc = context_->LoadDocumentFromMemory(document());
        if (!doc)
            throw std::runtime_error("RmlUi grid document failed");
        mount_ = doc->GetElementById("mount");
        if (!mount_)
            throw std::runtime_error("RmlUi grid mount missing");
        doc->Show();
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

    r4::RgbFrame render_frame(int width, bool measure_gpu = false, r4::RenderMarks* marks = nullptr) {
        capture_->begin(width, measure_gpu);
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
        auto frame = capture_->readback(width);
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
    return r4::check<RmlGrid>(argc, argv, entry);
}
