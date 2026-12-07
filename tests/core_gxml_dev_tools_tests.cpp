#include <graphics-ui/core/gxml_diagnostics.hpp>

#include <algorithm>
#include <iostream>
#include <string>
#include <string_view>

namespace {

int g_failures = 0;

void expect(bool cond, std::string_view msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    }
}

bool hasCompletion(const std::vector<graphics_ui::core::GxmlCompletionItem>& items, std::string_view label) {
    return std::any_of(items.begin(), items.end(), [&](const auto& it) { return it.label == label; });
}

} // namespace

int main() {
    using namespace graphics_ui::core;

    // 1) 공통 Property/Token/Template Part 메타데이터 검증.
    expect(!GxmlToolingMetadata::standardControlProperties().empty(), "Control properties metadata populated");
    expect(!GxmlToolingMetadata::standardTemplateParts().empty(), "Template parts metadata populated");
    const std::string meta_json = GxmlToolingMetadata::exportMetadataJson();
    expect(meta_json.find("\"control_properties\"") != std::string::npos &&
           meta_json.find("\"template_parts\"") != std::string::npos &&
           meta_json.find("\"PART_Border\"") != std::string::npos,
           "Metadata JSON exports control_properties and template_parts");

    // 2) LSP 자동완성 6종 컨텍스트(Tag / Property / Theme Token / Template Part / Pseudo / GCSS Property).
    {
        const auto c_tag = GxmlDevToolsEngine::complete("<Bu", false, 3);
        expect(hasCompletion(c_tag, "Button"), "Completion suggests Button tag");

        const auto c_prop = GxmlDevToolsEngine::complete("<Button la", false, 10);
        expect(hasCompletion(c_prop, "label"), "Completion suggests label property");

        const auto c_tok = GxmlDevToolsEngine::complete("Button { background: theme(acc", true, 30);
        expect(hasCompletion(c_tok, "accent"), "Completion suggests theme(accent) token");

        const auto c_part = GxmlDevToolsEngine::complete("Button::part(PART_B", true, 19);
        expect(hasCompletion(c_part, "PART_Border"), "Completion suggests ::part(PART_Border)");

        const auto c_pseudo = GxmlDevToolsEngine::complete("Button:hov", true, 10);
        expect(hasCompletion(c_pseudo, "hover"), "Completion suggests :hover pseudo-class");

        const auto c_gcss_prop = GxmlDevToolsEngine::complete("Button { back", true, 13);
        expect(hasCompletion(c_gcss_prop, "background"), "Completion suggests background GCSS property");
    }

    // 3) Hover 문서 조회.
    {
        const auto h_ctrl = GxmlDevToolsEngine::hover("<Button id=\"ok\"/>", false, 2);
        expect(h_ctrl && h_ctrl->category == "control" && h_ctrl->symbol == "Button", "Hover on Button control");

        const auto h_tok = GxmlDevToolsEngine::hover("Button { color: theme(accent); }", true, 24);
        expect(h_tok && h_tok->category == "theme_token" && h_tok->symbol == "accent", "Hover on theme token");

        const auto h_part = GxmlDevToolsEngine::hover("Button::part(PART_Border) { border-width: 1px; }", true, 16);
        expect(h_part && h_part->category == "template_part" && h_part->symbol == "PART_Border", "Hover on template part");
    }

    // 4) Go to Definition + Find References + Rename 교차 파일 검증.
    const std::string gxml_doc =
        "<!-- Header Comment -->\n"
        "<Window id=\"winRoot\">\n"
        "  <Button id=\"btnSubmit\" label=\"Submit\"/>\n"
        "  <ControlTemplate target=\"Button\"><Panel id=\"PART_Border\"><ContentPresenter/></Panel></ControlTemplate>\n"
        "</Window>\n";
    const std::string gcss_doc =
        "/* Palette Comment */\n"
        ":root { --brand-accent: #2563eb; }\n"
        "#btnSubmit { background: var(--brand-accent); color: theme(text_primary); }\n"
        "#btnSubmit:hover { opacity: 0.9; }\n"
        "Button::part(PART_Border) { border-width: 2px; }\n";

    {
        const auto def_btn = GxmlDevToolsEngine::goToDefinition("app.gxml", gxml_doc, "app.gcss", gcss_doc, "#btnSubmit");
        expect(def_btn && def_btn->file_path == "app.gxml" && def_btn->line == 3u, "Go to Definition locates #btnSubmit in GXML line 3");

        const auto def_var = GxmlDevToolsEngine::goToDefinition("app.gxml", gxml_doc, "app.gcss", gcss_doc, "--brand-accent");
        expect(def_var && def_var->file_path == "app.gcss" && def_var->line == 2u, "Go to Definition locates --brand-accent in GCSS line 2");

        const auto def_part = GxmlDevToolsEngine::goToDefinition("app.gxml", gxml_doc, "app.gcss", gcss_doc, "PART_Border");
        expect(def_part && def_part->file_path == "app.gxml" && def_part->line == 4u, "Go to Definition locates PART_Border in ControlTemplate");

        const auto refs_btn = GxmlDevToolsEngine::findReferences("app.gxml", gxml_doc, "app.gcss", gcss_doc, "btnSubmit");
        expect(refs_btn.size() == 3u, "Find References finds 1 GXML def + 2 GCSS refs for btnSubmit");

        const auto refs_var = GxmlDevToolsEngine::findReferences("app.gxml", gxml_doc, "app.gcss", gcss_doc, "--brand-accent");
        expect(refs_var.size() == 2u, "Find References finds def + var() usage for --brand-accent");

        const auto refs_part = GxmlDevToolsEngine::findReferences("app.gxml", gxml_doc, "app.gcss", gcss_doc, "PART_Border");
        expect(refs_part.size() == 2u, "Find References finds template def + ::part() ref for PART_Border");

        // Rename 검증(btnSubmit -> btnConfirm).
        auto ren = GxmlDevToolsEngine::renameSymbol(gxml_doc, gcss_doc, "btnSubmit", "btnConfirm");
        expect(ren && ren->edit_count == 3u &&
               ren->updated_gxml.find("id=\"btnConfirm\"") != std::string::npos &&
               ren->updated_gcss.find("#btnConfirm") != std::string::npos &&
               ren->updated_gcss.find("#btnSubmit") == std::string::npos,
               "Rename updated all 3 cross-file occurrences of btnSubmit -> btnConfirm");

        // 잘못된 Rename 식별자 거부.
        expect(!GxmlDevToolsEngine::renameSymbol(gxml_doc, gcss_doc, "btnSubmit", "bad name!"),
               "Invalid rename identifier rejected");
    }

    // 5) Formatter(주석 보존 + 멱등성 + 문법 오류 거부).
    {
        const std::string ugly_gxml = "<!-- Keep Me --><Window id=\"w\"><Panel id=\"p\"><Button id=\"b\"/></Panel></Window>";
        auto fmt1 = GxmlDevToolsEngine::formatGxml(ugly_gxml, 2);
        expect(static_cast<bool>(fmt1), "formatGxml succeeded");
        if (fmt1) {
            auto fmt2 = GxmlDevToolsEngine::formatGxml(*fmt1, 2);
            expect(fmt2 && *fmt2 == *fmt1, "formatGxml is idempotent");
            expect(fmt1->find("<!-- Keep Me -->") != std::string::npos &&
                   fmt1->find("    <Button id=\"b\"/>") != std::string::npos,
                   "formatGxml preserves comments and indents nested tags");
        }
        expect(!GxmlDevToolsEngine::formatGxml("<Window><Broken></Window>"), "formatGxml rejects invalid GXML");

        const std::string ugly_gcss = "/* Top Comment */ Button{background:#112233;color:#ffffff;}";
        auto gfmt1 = GxmlDevToolsEngine::formatGcss(ugly_gcss, 2);
        expect(static_cast<bool>(gfmt1), "formatGcss succeeded");
        if (gfmt1) {
            auto gfmt2 = GxmlDevToolsEngine::formatGcss(*gfmt1, 2);
            expect(gfmt2 && *gfmt2 == *gfmt1, "formatGcss is idempotent");
            expect(gfmt1->find("/* Top Comment */") != std::string::npos &&
                   gfmt1->find("  background:#112233;") != std::string::npos,
                   "formatGcss preserves comments and formats declarations");
        }
        expect(!GxmlDevToolsEngine::formatGcss("Button { background: "), "formatGcss rejects invalid GCSS");
    }

    if (g_failures == 0) {
        std::cout << "core_gxml_dev_tools_contracts PASS (completions=6/6, hover=true, def=3/3, refs=3/3, rename=true, formatter_idempotent=true)\n";
        return 0;
    }
    std::cerr << "core_gxml_dev_tools_contracts FAILED (" << g_failures << " failures)\n";
    return 1;
}
