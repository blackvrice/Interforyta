// Windows Win32 + D3D12 독립 다중 줄 CodeEditor 통합 앱 (P13-11: P13-03/04/08 Windows 범위)
// C++/GXML/GCSS 증분 구문 강조(문서 비오염 데코레이션), 다중 커서, 검색/치환, 들여쓰기,
// 코드 접기, 격리 IME 조합, 100k 행 visible-only 가상화를 D3D12로 통합 렌더링·검증한다.
#include <graphics-ui/core/code_editor.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/syntax.hpp>
#include <graphics-ui/sdk/renderer.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef DrawText

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace core = graphics_ui::core;
namespace sdk = graphics_ui::sdk;
using Color = core::RenderColor;

constexpr std::uint32_t kWidth = 1080;
constexpr std::uint32_t kHeight = 700;
constexpr core::FontId kMonoFont = 1;
constexpr core::FontId kUiFont = 2;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class T>
T mustCore(core::Result<T> result, std::string_view context) {
    if (!result) throw std::runtime_error(std::string(context) + " (core error)");
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

template<class T>
T mustSdk(sdk::Result<T> result, std::string_view context) {
    if (!result) throw std::runtime_error(std::string(context) + ": " + result.error().message);
    if constexpr (!std::is_void_v<T>) return std::move(*result);
}

std::size_t countChangedPixels(const sdk::OffscreenImage& a, const sdk::OffscreenImage& b) {
    require(a.width == b.width && a.height == b.height && a.pixels.size() == b.pixels.size(), "이미지 크기 불일치");
    std::size_t diff = 0;
    for (std::size_t i = 0; i < a.pixels.size(); ++i) {
        if (a.pixels[i].red != b.pixels[i].red || a.pixels[i].green != b.pixels[i].green ||
            a.pixels[i].blue != b.pixels[i].blue || a.pixels[i].alpha != b.pixels[i].alpha) {
            ++diff;
        }
    }
    return diff;
}

Color tokenColor(core::SyntaxTokenKind kind) noexcept {
    switch (kind) {
        case core::SyntaxTokenKind::keyword: return Color{198, 120, 221, 255};
        case core::SyntaxTokenKind::type_name: return Color{229, 192, 123, 255};
        case core::SyntaxTokenKind::string_literal: return Color{152, 195, 121, 255};
        case core::SyntaxTokenKind::number_literal: return Color{209, 154, 102, 255};
        case core::SyntaxTokenKind::comment: return Color{110, 122, 142, 255};
        case core::SyntaxTokenKind::tag_name: return Color{224, 108, 117, 255};
        case core::SyntaxTokenKind::attribute_name: return Color{209, 154, 102, 255};
        case core::SyntaxTokenKind::property_name: return Color{97, 175, 239, 255};
        case core::SyntaxTokenKind::preprocessor: return Color{86, 182, 194, 255};
        case core::SyntaxTokenKind::error: return Color{248, 113, 113, 255};
        default: return Color{226, 232, 240, 255};
    }
}

struct EditorDecoration {
    std::size_t line{};
    std::size_t col_start{};
    std::size_t col_len{};
    Color underline_color;
};

struct CodeEditorView {
    std::unique_ptr<core::ComponentTree> tree;
    core::ComponentHandle root{};
    std::unique_ptr<core::CodeEditorModel> editor;
    std::unique_ptr<core::SyntaxHighlighter> syntax;
    core::SyntaxLanguage language{core::SyntaxLanguage::cpp};
    std::string title{"main.cpp"};
    std::vector<EditorDecoration> decorations;

    void init(core::SyntaxLanguage lang, std::string_view name, std::string_view content) {
        tree = mustCore(core::ComponentTree::create(), "ComponentTree::create");
        require(tree->commit(std::array{core::ComponentSpec{std::nullopt, 1, 0}}) == 1, "ComponentTree commit");
        root = tree->snapshot().value().components.front().handle;

        language = lang;
        title = std::string(name);
        core::CodeEditorConfig cfg{};
        cfg.line_height = 22.0;
        cfg.glyph_advance = 8.4;
        cfg.gutter_width = 64.0;
        cfg.overscan_lines = 4;
        editor = mustCore(core::CodeEditorModel::create(content, cfg), "CodeEditorModel::create");
        editor->setFocused(true);
        syntax = mustCore(core::SyntaxHighlighter::create(lang), "SyntaxHighlighter::create");
        (void)mustCore(syntax->sync(editor->document()), "syntax sync");
    }

    void resyncSyntax() {
        const auto doc_rev = editor->document().revision();
        if (!syntax->isSynced() || syntax->syncedRevision() != doc_rev) {
            (void)mustCore(syntax->sync(editor->document()), "syntax resync");
        }
    }

    core::DisplayList buildDisplayList(double w, double h, std::size_t* out_realized_lines = nullptr) {
        resyncSyntax();
        const core::LayoutRect vp{0, 0, w, h};
        const core::LayoutRect editor_rect{0, 34, w, h - 62};
        const auto frame = mustCore(editor->layoutViewport(editor_rect), "layoutViewport");
        if (out_realized_lines) *out_realized_lines = frame.lines.size();

        std::vector<core::DrawCommand> draws;
        // 전체 배경
        draws.push_back(core::FillRect{vp, Color{20, 22, 28, 255}});
        // 헤더 바
        draws.push_back(core::FillRect{{0, 0, w, 34}, Color{30, 34, 43, 255}});
        draws.push_back(core::DrawText{{14, 8, w - 28, 20}, kUiFont, 13.0,
                                       "CodeEditor [" + title + "]  |  Lines: " + std::to_string(frame.total_lines) +
                                           "  |  Cursors: " + std::to_string(editor->selections().size()) +
                                           "  |  Folds: " + std::to_string(editor->foldedRanges().size()),
                                       Color{235, 240, 248, 255}});

        // 거터 배경
        draws.push_back(core::FillRect{{editor_rect.x, editor_rect.y, editor->config().gutter_width, editor_rect.height}, Color{25, 28, 35, 255}});

        // 선택 영역 하이라이트
        for (const auto& sr : frame.selection_rects) {
            draws.push_back(core::FillRect{sr, Color{37, 99, 235, 110}});
        }

        const auto doc_rev = editor->document().revision();
        const double adv = editor->config().glyph_advance;

        // 가시 행 + 구문 강조 + 비오염 데코레이션 렌더링
        for (const auto& line : frame.lines) {
            if (!line.in_viewport) continue;
            // 줄 번호
            draws.push_back(core::DrawText{{line.gutter_bounds.x + 8, line.gutter_bounds.y + 2, line.gutter_bounds.width - 12, line.gutter_bounds.height},
                                           kMonoFont, 12.5, std::to_string(line.line_number), Color{110, 122, 144, 255}});

            // 구문 강조 스팬 (문서 비변경)
            const auto spans_res = syntax->lineSpans(doc_rev, line.line_index);
            if (spans_res && !spans_res->spans.empty()) {
                for (const auto& sp : spans_res->spans) {
                    if (sp.begin >= line.text.size() || sp.end <= sp.begin) continue;
                    const std::size_t clamped_end = std::min(sp.end, line.text.size());
                    const std::string seg = line.text.substr(sp.begin, clamped_end - sp.begin);
                    const double sx = line.text_bounds.x + static_cast<double>(sp.begin) * adv;
                    draws.push_back(core::DrawText{{sx, line.text_bounds.y + 2, line.text_bounds.width, line.text_bounds.height},
                                                   kMonoFont, 13.0, seg, tokenColor(sp.kind)});
                }
            } else if (!line.text.empty()) {
                draws.push_back(core::DrawText{{line.text_bounds.x, line.text_bounds.y + 2, line.text_bounds.width, line.text_bounds.height},
                                               kMonoFont, 13.0, line.text, Color{226, 232, 240, 255}});
            }

            // 외부 데코레이션(진단 밑줄 등; 문서 비오염)
            for (const auto& dec : decorations) {
                if (dec.line == line.line_index) {
                    const double dx = line.text_bounds.x + static_cast<double>(dec.col_start) * adv;
                    const double dw = std::max(adv, static_cast<double>(dec.col_len) * adv);
                    draws.push_back(core::FillRect{{dx, line.text_bounds.y + line.text_bounds.height - 3.0, dw, 2.5}, dec.underline_color});
                }
            }
        }

        // 캐럿 및 IME 조합 프리뷰 렌더링 (preedit은 TextDocument를 수정하지 않음)
        if (frame.caret_rect) {
            draws.push_back(core::FillRect{*frame.caret_rect, Color{96, 165, 250, 255}});
            if (const auto comp = editor->composition(); comp && !comp->preview_utf8.empty()) {
                const double pw = std::max(60.0, static_cast<double>(comp->preview_utf8.size()) * adv);
                const core::LayoutRect pre_bg{frame.caret_rect->x, frame.caret_rect->y, pw, frame.caret_rect->height};
                draws.push_back(core::FillRect{pre_bg, Color{56, 72, 104, 240}});
                draws.push_back(core::FillRect{{pre_bg.x, pre_bg.y + pre_bg.height - 2.0, pre_bg.width, 2.0}, Color{250, 204, 21, 255}});
                draws.push_back(core::DrawText{{pre_bg.x + 2, pre_bg.y + 2, pre_bg.width, pre_bg.height},
                                               kMonoFont, 13.0, comp->preview_utf8, Color{254, 249, 195, 255}});
            }
        }

        // 하단 상태 바
        draws.push_back(core::FillRect{{0, h - 28, w, 28}, Color{28, 32, 40, 255}});
        draws.push_back(core::DrawText{{14, h - 22, w - 28, 18}, kUiFont, 12.0,
                                       "Realized: " + std::to_string(frame.lines.size()) + " / " + std::to_string(frame.total_lines) +
                                           " lines  |  Rev: " + std::to_string(doc_rev) +
                                           "  |  IME: " + (editor->composition() ? "composing" : "idle"),
                                       Color{168, 184, 208, 255}});

        const auto snap = tree->snapshot().value();
        core::LayoutStyle root_style{};
        root_style.preferred_width = w;
        root_style.preferred_height = h;
        const auto layout = core::arrangeLayout(
            core::measureLayout(snap, std::array{core::LayoutNode{root, root_style, {}}}).value()).value();
        return core::buildDisplayList(layout, std::array{core::RenderNode{root, false, draws}}).value();
    }
};

class HiddenWindow {
public:
    HiddenWindow(std::uint32_t w, std::uint32_t h) {
        RECT r{0, 0, static_cast<LONG>(w), static_cast<LONG>(h)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        hwnd_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"GraphicsUI CodeEditor Verify",
                                WS_OVERLAPPEDWINDOW, 0, 0, r.right - r.left, r.bottom - r.top,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        require(hwnd_ != nullptr && !IsWindowVisible(hwnd_), "숨김 Win32 창 생성 실패");
    }
    ~HiddenWindow() {
        if (hwnd_) DestroyWindow(hwnd_);
    }
    HWND hwnd() const noexcept { return hwnd_; }

private:
    HWND hwnd_{};
};

void runVerify(sdk::AdapterClass adapter_class, bool validation) {
    HiddenWindow win(kWidth, kHeight);
    sdk::Options opt{};
    opt.backend = sdk::Backend::d3d12;
    opt.adapter_class = adapter_class;
    opt.validation = validation;

    auto renderer = mustSdk(sdk::Renderer::create(opt), "Renderer::create");
    const auto baseline = mustSdk(renderer->resourceStatistics(), "baseline");
    mustSdk(renderer->registerFont(kMonoFont, "Consolas"), "registerFont Consolas");
    mustSdk(renderer->registerFont(kUiFont, "Segoe UI"), "registerFont Segoe UI");
    mustSdk(renderer->attachSurface({win.hwnd(), kWidth, kHeight}), "attachSurface");

    auto renderView = [&](CodeEditorView& view, std::size_t* realized_out = nullptr) {
        const auto dl = view.buildDisplayList(kWidth, kHeight, realized_out);
        const auto ticket = mustSdk(renderer->submitSurfaceFrame(dl, Color{20, 22, 28, 255}), "submitSurfaceFrame");
        auto img = mustSdk(renderer->finishFrame(ticket), "finishFrame");
        if (validation) require(img.validation_errors.value_or(1) == 0, "D3D12 validation 오류");
        return img;
    };

    std::size_t total_changed = 0;

    // 1. C++ 독립 에디터: 구문 강조 + 비오염 데코레이션 + 다중 커서 + 검색/치환 + 접기 + 격리 IME
    {
        const std::string cpp_src =
            "#include <iostream>\n"
            "int computeSum(int a, int b) {\n"
            "    int alpha = a + 1;\n"
            "    int beta = b + 2;\n"
            "    return alpha + beta;\n"
            "}\n"
            "int main() {\n"
            "    int alpha = computeSum(10, 20);\n"
            "    return alpha;\n"
            "}\n";
        CodeEditorView view;
        view.init(core::SyntaxLanguage::cpp, "main.cpp", cpp_src);
        const auto img0 = renderView(view);

        // 데코레이션 추가 시 문서 revision 불변 검증 (decorations no document mutation)
        const auto rev_before_dec = view.editor->document().revision();
        view.decorations.push_back({2, 4, 16, Color{248, 113, 113, 255}});
        const auto img_dec = renderView(view);
        require(view.editor->document().revision() == rev_before_dec, "데코레이션이 문서를 변경함");
        const auto d_dec = countChangedPixels(img0, img_dec);
        require(d_dec > 20, "데코레이션 픽셀 변화 미검출");
        total_changed += d_dec;

        // 다중 커서 + 동시 삽입 + 단일 원자 Undo/Redo
        const auto pos1 = cpp_src.find("alpha");
        const auto pos2 = cpp_src.find("alpha", pos1 + 1);
        mustCore(view.editor->setSelection(pos1, pos1), "setSelection");
        mustCore(view.editor->addCursor(pos2, pos2), "addCursor");
        require(view.editor->selections().size() == 2, "다중 커서 2개 미설정");
        mustCore(view.editor->insertText("v_"), "multi-cursor insert");
        const auto img_mc = renderView(view);
        total_changed += countChangedPixels(img_dec, img_mc);
        require(mustCore(view.editor->undo(), "atomic undo"), "원자 undo 실패");
        require(mustCore(view.editor->redo(), "atomic redo"), "원자 redo 실패");
        require(mustCore(view.editor->undo(), "restore"), "원복 undo 실패");
        view.editor->clearSecondaryCursors();

        // 검색/치환 + 들여쓰기
        const auto hits = mustCore(view.editor->findAll("alpha", {true, true}), "findAll");
        require(hits.size() >= 3, "findAll 매치 수 부족");
        const auto replaced = mustCore(view.editor->replaceAll("alpha", "gamma", {true, true}), "replaceAll");
        require(replaced >= 3, "replaceAll 치환 수 부족");
        (void)mustCore(view.editor->indentSelectedLines(true), "indent");
        (void)mustCore(view.editor->outdentSelectedLines(), "outdent");

        // 코드 접기(folding) -> 숨김 행 확인 + 픽셀 변화 -> 펼치기
        mustCore(view.editor->foldRange(1, 5), "foldRange");
        require(view.editor->isLineHidden(3) && view.editor->foldedRanges().size() == 1, "코드 접기 상태 불일치");
        const auto img_fold = renderView(view);
        const auto d_fold = countChangedPixels(img_mc, img_fold);
        require(d_fold > 500, "코드 접기 픽셀 변화 미검출");
        total_changed += d_fold;
        view.editor->unfoldAll();

        // 격리 IME 조합: preedit 동안 TextDocument revision 불변, commit 시에만 반영
        mustCore(view.editor->setSelection(0, 0), "caret 0");
        const auto rev_before_ime = view.editor->document().revision();
        const auto tok = mustCore(view.editor->beginComposition(), "beginComposition");
        mustCore(view.editor->updateComposition(tok, "한글조합", {0, 12}), "updateComposition");
        require(view.editor->document().revision() == rev_before_ime, "IME preedit이 문서를 오염시킴");
        const auto img_ime = renderView(view);
        const auto d_ime = countChangedPixels(img_fold, img_ime);
        require(d_ime > 100, "IME preedit 픽셀 변화 미검출");
        total_changed += d_ime;
        mustCore(view.editor->commitComposition(tok, "// 한글주석\n"), "commitComposition");
        require(view.editor->document().revision() > rev_before_ime, "IME commit 후 문서 미갱신");

        // 포커스 상실 시 활성 IME 자동 취소 (문서 불변)
        const auto rev_before_blur = view.editor->document().revision();
        const auto tok2 = mustCore(view.editor->beginComposition(), "beginComposition 2");
        mustCore(view.editor->updateComposition(tok2, "취소예정", {0, 12}), "updateComposition 2");
        view.editor->setFocused(false);
        require(!view.editor->composition().has_value() && view.editor->document().revision() == rev_before_blur,
                "포커스 상실 시 IME 자동 취소/문서 불변 실패");
    }

    // 2. GXML 및 GCSS 언어 구문 강조 렌더링 검증
    {
        CodeEditorView gxml_view;
        gxml_view.init(core::SyntaxLanguage::gxml, "view.gxml",
                       "<?xml version=\"1.0\"?>\n<Window id=\"root\" width=\"800\">\n  <Button id=\"ok\" text=\"Save\"/>\n</Window>\n");
        const auto img_gxml = renderView(gxml_view);

        CodeEditorView gcss_view;
        gcss_view.init(core::SyntaxLanguage::gcss, "theme.gcss",
                       ":root {\n  background-color: #181C24;\n  font-size: 14px;\n}\n");
        const auto img_gcss = renderView(gcss_view);
        total_changed += countChangedPixels(img_gxml, img_gcss);
    }

    // 3. 100,000행 대용량 문서 visible-only 레이아웃 & 중간 스크롤 검증
    std::size_t large_realized = 0;
    {
        std::string huge;
        huge.reserve(100'000 * 32);
        for (int i = 0; i < 100'000; ++i) {
            huge += "int value_" + std::to_string(i) + " = " + std::to_string(i) + ";\n";
        }
        CodeEditorView huge_view;
        huge_view.init(core::SyntaxLanguage::cpp, "large_100k.cpp", huge);
        const core::LayoutRect editor_rect{0, 34, kWidth, kHeight - 62};
        mustCore(huge_view.editor->setScrollOffset(editor_rect, {0.0, 50'000.0 * 22.0}), "scroll 50k");
        const auto img_huge = renderView(huge_view, &large_realized);
        require(large_realized > 0 && large_realized <= 45, "100k 문서 visible-only 유계 실체화 위반");
        (void)img_huge;
    }

    mustSdk(renderer->detachSurface(), "detachSurface");
    mustSdk(renderer->resetGlyphAtlas(), "resetGlyphAtlas");
    const auto final_stats = mustSdk(renderer->resourceStatistics(), "final stats");
    require(final_stats.active_surfaces == 0 && final_stats.pending_frames == 0 && final_stats.native_pending_submissions == 0,
            "종료 후 잔여 표면/제출 존재");
    require(final_stats.native_resources == baseline.native_resources, "종료 후 native_resources 누수 감지");

    const auto& sel = renderer->selection();
    std::cout << "gui_sdk_code_editor PASS"
              << " adapter=\"" << (sel.adapter ? sel.adapter->name : std::string("unknown")) << "\""
              << " validation=" << (validation ? "true" : "false")
              << " languages=3"
              << " large_100k_realized=" << large_realized
              << " total_changed_pixels=" << total_changed
              << " native_resources=" << final_stats.native_resources << "\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        bool verify_mode = false;
        sdk::AdapterClass adapter_class = sdk::AdapterClass::hardware;
        bool validation = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--verify") verify_mode = true;
            else if (arg == "--warp") adapter_class = sdk::AdapterClass::software;
            else if (arg == "--hardware") adapter_class = sdk::AdapterClass::hardware;
            else if (arg == "--validation") validation = true;
            else if (arg == "--no-validation") validation = false;
            else throw std::runtime_error("알 수 없는 인자: " + std::string(arg));
        }
        if (verify_mode) {
            runVerify(adapter_class, validation);
            return 0;
        }

        // 대화형 창 모드 (GetMessageW 이벤트 구동)
        CodeEditorView view;
        view.init(core::SyntaxLanguage::cpp, "interactive.cpp",
                  "#include <iostream>\nint main() {\n    std::cout << \"Hello GraphicsUI CodeEditor\\n\";\n    return 0;\n}\n");

        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"GraphicsUiCodeEditorWindow";
        RegisterClassW(&wc);

        RECT r{0, 0, static_cast<LONG>(kWidth), static_cast<LONG>(kHeight)};
        AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"GraphicsUI CodeEditor (D3D12)",
                                    WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                    r.right - r.left, r.bottom - r.top,
                                    nullptr, nullptr, wc.hInstance, nullptr);
        require(hwnd != nullptr, "Win32 창 생성 실패");

        sdk::Options opt{};
        opt.backend = sdk::Backend::d3d12;
        opt.adapter_class = adapter_class;
        opt.validation = validation;
        auto renderer = mustSdk(sdk::Renderer::create(opt), "Renderer::create");
        mustSdk(renderer->registerFont(kMonoFont, "Consolas"), "registerFont Consolas");
        mustSdk(renderer->registerFont(kUiFont, "Segoe UI"), "registerFont Segoe UI");
        mustSdk(renderer->attachSurface({hwnd, kWidth, kHeight}), "attachSurface");

        auto present_now = [&]() {
            (void)mustSdk(renderer->presentSurface(view.buildDisplayList(kWidth, kHeight), Color{20, 22, 28, 255}), "presentSurface");
        };
        present_now();

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_CHAR && msg.wParam >= 32 && msg.wParam < 127) {
                std::string s(1, static_cast<char>(msg.wParam));
                (void)view.editor->insertText(s);
                present_now();
            } else if (msg.message == WM_PAINT) {
                present_now();
            }
        }
        (void)renderer->detachSurface();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "gui_sdk_code_editor FAIL: " << ex.what() << "\n";
        return 1;
    }
}
