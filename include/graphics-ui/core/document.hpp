#pragma once

#include <graphics-ui/core/controls.hpp>
#include <graphics-ui/core/state_store.hpp>

namespace graphics_ui::core {

enum class DocumentKind {
    window, panel, stack_panel, grid, flex_panel, text_block, text_box, button,
    menu_bar, menu_item, toolbar, status_bar, ribbon, dialog, splitter,
    tab_control, tab_item, property_grid, node_graph, virtual_canvas, code_editor,
};
enum class DocumentRelation { none, child, descendant };
enum class DocumentState { none, disabled, focus, hover, pressed };

struct DocumentSelectorPart {
    std::optional<DocumentKind> type;
    std::string id;
    std::vector<std::string> classes;
    DocumentState state = DocumentState::none;
    bool root{};
    DocumentRelation relation = DocumentRelation::none; // Relation to the preceding part.
};

struct DocumentStyle {
    std::optional<double> width, height, gap, font_size;
    std::optional<LayoutInsets> padding;
    std::optional<RenderColor> color, background;
    std::optional<FontId> font;
};

struct DocumentRule {
    std::vector<DocumentSelectorPart> selector;
    DocumentStyle style;
};

struct DocumentNode {
    std::string id;
    std::optional<std::size_t> parent;
    DocumentKind type = DocumentKind::panel;
    std::vector<std::string> classes;
    // Instance roots can also match IDs from the component template.
    std::vector<std::string> template_ids;
    bool horizontal{};
    std::uint32_t columns = 1;
    DocumentStyle style;
    std::string text, text_field, enabled_field, command;
    bool enabled = true;
};

struct Document {
    std::vector<DocumentNode> nodes;
    std::vector<DocumentRule> rules;
};

struct DocumentField {
    std::string name;
    StateField field;
};

struct DocumentCommand {
    using Invoke = std::function<Result<void>()>;
    using Edit = std::function<Result<void>(std::string_view)>;
    std::string name;
    std::variant<Invoke, Edit> handler;
    // Edit handlers publish the proposed text to this registered field on success.
    std::string writes;
};

struct DocumentHost {
    std::vector<DocumentField> fields;
    std::vector<DocumentCommand> commands;
};

/// 외부 호스트(ComponentTree/InputDispatcher/StateStore)에 DocumentSession을 마운트하기 위한 대상 정보.
/// 지정된 호스트 객체들은 세션이 언마운트/소멸될 때까지 유효해야 하며 동일 UI 스레드에서 소유되어야 한다.
struct DocumentMountTarget {
    ComponentTree* tree{};
    InputDispatcher* input{};
    StateStore* store{};
    /// 선택적 호스트 부모 핸들. 지정 시 해당 노드 아래 서브트리로 혼합 마운트하고, 비어 있으면 루트로 마운트한다.
    std::optional<ComponentHandle> parent;
    /// 혼합/중첩 마운트 시 ComponentKey 충돌을 방지하기 위한 네임스페이스 키(0이면 자동 할당).
    std::uint64_t mount_key{};
};

class DocumentSession {
public:
    using Setup = std::function<Result<DocumentHost>(StateStore&)>;

    // The session, its controls, and callbacks belong to the creating UI thread.
    [[nodiscard]] static Result<std::unique_ptr<DocumentSession>> create(Document document, Setup setup = {});
    /// 외부 호스트 트리·입력 디스패처·상태 저장소에 문서를 마운트한다. 실패 시 호스트 트리와 핸들러를 이전 상태로 롤백한다.
    [[nodiscard]] static Result<std::unique_ptr<DocumentSession>> mount(
        Document document, DocumentMountTarget target, Setup setup = {});
    DocumentSession(const DocumentSession&) = delete;
    DocumentSession& operator=(const DocumentSession&) = delete;
    ~DocumentSession() noexcept;

    /// 마운트된 세션을 언마운트하고 호스트 트리·입력 핸들러에서 세션 노드를 제거한다.
    [[nodiscard]] Result<void> unmount() noexcept;
    [[nodiscard]] bool isMounted() const noexcept;
    [[nodiscard]] bool isExternalHost() const noexcept;
    [[nodiscard]] std::optional<ComponentHandle> hostParent() const noexcept;

    // A failed render keeps the previous layout and display list available.
    [[nodiscard]] Result<void> render(LayoutConstraints offer = {});
    [[nodiscard]] Result<DispatchResult> pointer(PointerEvent event);
    [[nodiscard]] Result<DispatchResult> key(KeyEvent event);
    [[nodiscard]] Result<bool> editText(std::string_view id, TextEdit edit);
    [[nodiscard]] Result<std::optional<ComponentHandle>> find(std::string_view id) const noexcept;

    [[nodiscard]] const LayoutFrame& layout() const & noexcept;
    [[nodiscard]] const DisplayList& display() const & noexcept;

private:
    struct Impl;
    explicit DocumentSession(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace graphics_ui::core
