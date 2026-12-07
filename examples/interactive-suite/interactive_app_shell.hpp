#pragma once

// Interactive GUI 스위트 공통 부트스트랩 셸이다.
// 내부 구현 헤더나 OS/GPU 헤더 없이 오직 GraphicsUI::Core 공개 API만 사용한다.

#include <graphics-ui/core/control_templates.hpp>
#include <graphics-ui/core/official_themes.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/theme_engine.hpp>
#include <graphics-ui/core/ui_control_runtime.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace graphics_ui::examples::interactive {

// 대화형 앱 실행 설정이다.
struct InteractiveAppConfig {
    std::string title{"GraphicsUI Interactive App"};
    core::LayoutSize viewport{1280.0, 720.0};
    double dpi_scale{1.0};
    std::string initial_theme_id{"fluent2.dark"};
};

// 단일 프레임 렌더링 및 상호작용 결과 요약이다.
struct InteractiveFrameReport {
    std::size_t draw_command_count{0};
    std::size_t semantic_node_count{0};
    std::uint64_t layout_pass_count{0};
    std::uint64_t input_events_dispatched{0};
    std::string active_theme_id;
};

// UiControlHost + ThemeManager + ControlTemplateRegistry + MockRenderer 공통 셸이다.
// P32-01에서 Native Window / GPU Surface 어댑터를 이 셸 위로 확장 연결한다.
class InteractiveAppShell {
public:
    [[nodiscard]] static core::Result<std::unique_ptr<InteractiveAppShell>> create(
        InteractiveAppConfig config) {
        auto tm_res = core::ThemeManager::create();
        if (!tm_res) return std::unexpected(tm_res.error());
        std::shared_ptr<core::ThemeManager> tm = std::move(*tm_res);

        // 공식 내장 테마 팩 등록 후 초기 테마 활성화.
        if (auto reg = core::registerAllOfficialThemes(*tm); !reg) {
            return std::unexpected(reg.error());
        }
        if (!config.initial_theme_id.empty()) {
            if (auto act = tm->setTheme(config.initial_theme_id); !act) {
                return std::unexpected(act.error());
            }
        }

        auto tpl_res = core::ControlTemplateRegistry::create();
        if (!tpl_res) return std::unexpected(tpl_res.error());
        std::shared_ptr<core::ControlTemplateRegistry> templates = std::move(*tpl_res);
        auto host_res = core::UiControlHost::create(tm, templates);
        if (!host_res) return std::unexpected(host_res.error());

        if (auto dpi = (*host_res)->setDpiScale(config.dpi_scale); !dpi) {
            return std::unexpected(dpi.error());
        }

        return std::unique_ptr<InteractiveAppShell>(
            new InteractiveAppShell(std::move(config), std::move(tm), std::move(templates), std::move(*host_res)));
    }

    [[nodiscard]] core::UiControlHost& host() noexcept { return *host_; }
    [[nodiscard]] const core::UiControlHost& host() const noexcept { return *host_; }
    [[nodiscard]] core::ThemeManager& themeManager() noexcept { return *theme_manager_; }
    [[nodiscard]] const InteractiveAppConfig& config() const noexcept { return config_; }

    // 요소 중앙 좌표로 포인터 이동 -> 누름 -> 뗌 클릭 시퀀스를 디스패치한다.
    [[nodiscard]] core::Result<void> clickElementCenter(std::string_view element_id) {
        if (auto lay = host_->layout(config_.viewport); !lay) {
            return std::unexpected(lay.error());
        }
        const auto bounds = host_->elementBounds(element_id);
        if (!bounds) return std::unexpected(core::ErrorCode::invalid_argument);
        const double cx = bounds->x + bounds->width * 0.5;
        const double cy = bounds->y + bounds->height * 0.5;
        if (auto r = host_->dispatchPointerMove(cx, cy); !r) return std::unexpected(r.error());
        if (auto r = host_->dispatchPointerDown(cx, cy); !r) return std::unexpected(r.error());
        if (auto r = host_->dispatchPointerUp(cx, cy); !r) return std::unexpected(r.error());
        input_events_ += 3;
        return {};
    }

    // 요소에 포커스를 주고 UTF-8 텍스트 입력을 디스패치한다.
    [[nodiscard]] core::Result<void> typeTextInto(std::string_view element_id, std::string_view utf8_text) {
        if (auto f = host_->setFocus(element_id); !f) return std::unexpected(f.error());
        if (auto t = host_->dispatchTextInput(utf8_text); !t) return std::unexpected(t.error());
        input_events_ += 2;
        return {};
    }

    // 테마를 실시간 전환한다.
    [[nodiscard]] core::Result<void> switchTheme(std::string_view theme_id) {
        return theme_manager_->setTheme(theme_id);
    }

    // 현재 뷰포트로 DisplayList를 생성하고 프레임 지표를 반환한다.
    [[nodiscard]] core::Result<InteractiveFrameReport> renderFrame() {
        auto dl_res = host_->buildDisplayListForViewport(config_.viewport);
        if (!dl_res) return std::unexpected(dl_res.error());

        InteractiveFrameReport report;
        report.draw_command_count = dl_res->commands().size();
        report.semantic_node_count = host_->semanticSnapshot().nodes.size();
        report.layout_pass_count = host_->layoutPassCount();
        report.input_events_dispatched = input_events_;
        report.active_theme_id = theme_manager_->activeTheme().id;
        return report;
    }

private:
    InteractiveAppShell(
        InteractiveAppConfig config,
        std::shared_ptr<core::ThemeManager> tm,
        std::shared_ptr<core::ControlTemplateRegistry> templates,
        std::unique_ptr<core::UiControlHost> host)
        : config_(std::move(config)),
          theme_manager_(std::move(tm)),
          templates_(std::move(templates)),
          host_(std::move(host)) {}

    InteractiveAppConfig config_;
    std::shared_ptr<core::ThemeManager> theme_manager_;
    std::shared_ptr<core::ControlTemplateRegistry> templates_;
    std::unique_ptr<core::UiControlHost> host_;
    std::uint64_t input_events_{0};
};

} // namespace graphics_ui::examples::interactive
