// 14. Designer App (DesignerEngine GXML 노드 파싱 및 스팬 추출)
#include <graphics-ui/core/designer_engine.hpp>
#include <iostream>

using namespace graphics_ui::core;

int main() {
    auto engine = DesignerEngine::create();
    if (!engine) return 1;
    const char* gxml = R"(<Window id="main"><Button id="okBtn" text="OK" /></Window>)";
    auto rev = (*engine)->loadDocument(gxml);
    if (!rev || *rev == 0) return 2;
    std::cout << "EX14_DESIGNER_APP_PASS doc_rev=" << *rev << "\n";
    return 0;
}
