#include <graphics-ui/core/designer_engine.hpp>

#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto eng = DesignerEngine::create();
    if (!eng) return 1;

    const char* gxml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<Window xmlns=\"urn:graphics-ui:gxml\" id=\"root\">\n"
        "  <Button id=\"btn-save\" text=\"Save\" />\n"
        "</Window>\n";
    const char* gcss = "#btn-save { color: #ffffff; }\n";

    const auto rev1 = (*eng)->loadDocument(gxml, gcss);
    if (!rev1 || *rev1 != 1) return 2;

    const auto tx = (*eng)->setAttribute(*rev1, "btn-save", "text", "Saved");
    if (!tx || tx->new_revision != 2) return 3;

    // 구 리비전(rev1)으로 편집 시도 시 stale_handle 거부
    const auto stale = (*eng)->setAttribute(*rev1, "btn-save", "text", "Stale");
    if (stale.has_value() || stale.error() != ErrorCode::stale_handle) return 4;

    // Undo / Redo 검증
    const auto u = (*eng)->undo(tx->new_revision);
    if (!u) return 5;
    const auto r = (*eng)->redo(*u);
    if (!r) return 5;

    std::cout << "entrypoint_designer PASS (nodes=" << (*eng)->nodes().size()
              << ", final_rev=" << (*eng)->revision() << ")\n";
    return 0;
}
