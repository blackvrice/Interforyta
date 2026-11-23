#include "../common/runtime_components_host.hpp"
#include "../common/runtime_components_gl_frame.hpp"
#include "../common/runtime_animation.hpp"

#include <imgui.h>
#include <imgui_impl_opengl2.h>

namespace {
class ImGuiGrid {
    std::unique_ptr<r4::GlCapture> capture_;
    ImGuiContext* context_ = ImGui::CreateContext();
    std::vector<r4::Unit> units_;
    int width_ = r4::wide_width;

public:
    static constexpr std::string_view framework = "dear-imgui", scope = "frame-submissions",
                                      variant = "manual-grid-imgui-item-submission",
                                      capture_backend = "imgui-opengl2-framebuffer";

    explicit ImGuiGrid(bool capture)
        : capture_(capture ? std::make_unique<r4::GlCapture>() : nullptr) {
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {static_cast<float>(r4::wide_width), 900};
        if (capture_) {
            auto& style = ImGui::GetStyle();
            style.WindowPadding = {0, 0};
            style.WindowRounding = 0;
            style.WindowBorderSize = 0;
            style.FrameRounding = 0;
            style.FrameBorderSize = 0;
            style.FontSizeBase = 16;
            style.Colors[ImGuiCol_WindowBg] = {17.f / 255, 24.f / 255, 39.f / 255, 1};
            style.Colors[ImGuiCol_Button] = {32.f / 255, 39.f / 255, 55.f / 255, 1};
            if (!ImGui_ImplOpenGL2_Init()) {
                ImGui::DestroyContext(context_);
                throw std::runtime_error("R4 ImGui OpenGL2 renderer initialization failed");
            }
            return;
        }
        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    }

    ~ImGuiGrid() {
        if (capture_)
            ImGui_ImplOpenGL2_Shutdown();
        ImGui::DestroyContext(context_);
    }

    void create(const std::vector<r4::Unit>& units) {
        units_ = units;
        width_ = r4::wide_width;
    }
    void narrow() { width_ = r4::narrow_width; }
    void update(const r4::Unit& unit) { units_.at(unit.id) = unit; }
    void destroy() { units_.clear(); }

    void animate(r4::animation::State state) {
        namespace anim = r4::animation;
        ImGui::GetIO().DisplaySize = {anim::width, r4::frame_height};
        ImGui_ImplOpenGL2_NewFrame();
        ImGui::NewFrame();
        auto* list = ImGui::GetBackgroundDrawList();
        list->PushClipRect({anim::view_left, anim::view_top},
                           {anim::view_left + anim::view_width, anim::view_top + anim::view_height}, true);
        for (int i = 0; i < anim::page_rows; ++i) {
            const auto color = anim::row_color(state.first_row() + i);
            const float y = static_cast<float>(anim::view_top + i * anim::row_height - state.inset());
            list->AddRectFilled({anim::view_left, y}, {anim::view_left + anim::view_width, y + anim::row_height},
                                IM_COL32(color[0], color[1], color[2], 255));
        }
        list->PopClipRect();
        const auto x = static_cast<float>(state.x);
        list->AddRectFilled({x, anim::marker_y}, {x + anim::marker_size, anim::marker_y + anim::marker_size},
                            IM_COL32(255, 255, 255, state.alpha));
        ImGui::Render();
    }

    void observe(r4::Observation& observation) {
        const auto& spec = r4::grid;
        const int columns = width_ >= spec.breakpoint ? spec.wide_columns : spec.narrow_columns;
        const float cell_width = static_cast<float>(width_ - 2 * spec.padding - (columns - 1) * spec.gap) / columns;
        ImGui::GetIO().DisplaySize.x = static_cast<float>(width_);
        if (capture_)
            ImGui_ImplOpenGL2_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({static_cast<float>(width_), 900});
        const bool active = ImGui::Begin("R4 component grid", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs);
        try {
            if (!active)
                throw std::runtime_error("ImGui frame grid is inactive");
            const auto origin = ImGui::GetWindowPos();
            observation.width = ImGui::GetWindowWidth();
            for (const auto& unit : units_) {
                ImGui::SetCursorPos({
                    spec.padding + (unit.id % columns) * (cell_width + spec.gap),
                    static_cast<float>(spec.padding + (unit.id / columns) * (spec.cell_height + spec.gap)),
                });
                ImGui::PushID(unit.id);
                const auto id = ImGui::GetID(unit.label.c_str());
                ImGui::Button(unit.label.c_str(), {cell_width, static_cast<float>(spec.cell_height)});
                ImGui::PopID();
                if (id == 0 || ImGui::GetItemID() != id)
                    throw std::runtime_error("ImGui button was not submitted");
                const auto min = ImGui::GetItemRectMin();
                const auto max = ImGui::GetItemRectMax();
                observation.content_height = std::max(observation.content_height,
                    static_cast<double>(max.y - origin.y + spec.padding));
                observation.item(unit.id, {min.x - origin.x, min.y - origin.y, max.x - min.x, max.y - min.y},
                                 [&] { return unit; });
            }
        } catch (...) {
            ImGui::End();
            ImGui::EndFrame();
            throw;
        }
        ImGui::End();
        ImGui::Render();
    }

    r4::RgbFrame render_frame(int width, bool measure_gpu = false, r4::RenderMarks* marks = nullptr,
                              r4::GlObservedCalls* calls = nullptr) {
        capture_->begin(width, measure_gpu, calls);
        if (marks)
            marks->prepared = r4::PhaseClock::now();
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        if (marks)
            marks->drawn = r4::PhaseClock::now();
        auto frame = capture_->readback(width, calls);
        frame.renderer_work = r4::renderer_work_counters;
        return frame;
    }
};
}

int main(int argc, char** argv) {
    const auto entry = r4::PhaseClock::now();
    if (r4::animation::requested(argc, argv))
        return r4::animation::run<ImGuiGrid>(argc, argv, true);
    return r4::check<ImGuiGrid>(argc, argv, entry);
}
