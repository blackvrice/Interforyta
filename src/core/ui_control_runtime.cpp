#include <graphics-ui/core/ui_control_runtime.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace graphics_ui::core {
namespace {

constexpr KeyCode kTabKey = 9;
constexpr KeyCode kEnterKey = 13;
constexpr KeyCode kSpaceKey = 32;

SemanticRole toSemanticRole(TemplateControlKind kind) noexcept {
    switch (kind) {
    case TemplateControlKind::button:
    case TemplateControlKind::check_box: return SemanticRole::button;
    case TemplateControlKind::text_box: return SemanticRole::text_input;
    case TemplateControlKind::tab_item: return SemanticRole::tab;
    case TemplateControlKind::dialog_surface: return SemanticRole::dialog;
    case TemplateControlKind::menu_item: return SemanticRole::menu_item;
    default: return SemanticRole::group;
    }
}

TemplateControlKind tagToControlKind(std::string_view tag) noexcept {
    if (tag == "Button") return TemplateControlKind::button;
    if (tag == "CheckBox" || tag == "ToggleButton") return TemplateControlKind::check_box;
    if (tag == "TextBox" || tag == "TextInput" || tag == "PasswordBox") return TemplateControlKind::text_box;
    if (tag == "ProgressBar") return TemplateControlKind::progress_bar;
    if (tag == "MenuItem") return TemplateControlKind::menu_item;
    if (tag == "TabItem") return TemplateControlKind::tab_item;
    if (tag == "Dialog") return TemplateControlKind::dialog_surface;
    return TemplateControlKind::card_panel;
}

bool containsPoint(const LayoutRect& r, double x, double y) noexcept {
    return x >= r.x && y >= r.y && x < (r.x + r.width) && y < (r.y + r.height);
}

struct ElementRecord {
    UiElementSpec spec;
    std::uint64_t stable_key{0};
    SemanticNodeId semantic_id{0};
    ComponentHandle handle{};
    LayoutRect arranged_bounds{};
    std::unordered_map<std::string, StateValue> properties;
};

struct BindingEntry {
    std::string element_id;
    std::string prop_name;
    std::string field_name;
    BindingMode mode{BindingMode::one_way};
};

} // namespace

PropertyMetadataRegistry::PropertyMetadataRegistry() {
    (void)registerProperty({"text", StateType::text, StateValue{std::string{}}, false, true, false});
    (void)registerProperty({"enabled", StateType::boolean, StateValue{true}, false, true, true});
    (void)registerProperty({"checked", StateType::boolean, StateValue{false}, false, true, false});
    (void)registerProperty({"progress", StateType::number, StateValue{0.0}, false, true, false});
    (void)registerProperty({"width", StateType::number, StateValue{120.0}, true, true, false});
    (void)registerProperty({"height", StateType::number, StateValue{36.0}, true, true, false});
}

Result<void> PropertyMetadataRegistry::registerProperty(PropertyMetadata meta) {
    if (meta.name.empty()) return std::unexpected(ErrorCode::invalid_argument);
    props_[meta.name] = std::move(meta);
    return {};
}

std::optional<PropertyMetadata> PropertyMetadataRegistry::find(std::string_view name) const {
    if (const auto it = props_.find(std::string(name)); it != props_.end()) return it->second;
    return std::nullopt;
}

struct UiControlHost::Impl {
    std::shared_ptr<ThemeManager> theme_manager;
    std::shared_ptr<ControlTemplateRegistry> templates;
    std::unique_ptr<ComponentTree> tree;
    std::unique_ptr<SemanticTree> semantic;
    PropertyMetadataRegistry prop_registry;

    std::vector<ElementRecord> elements;
    std::unordered_map<std::string, std::size_t> id_index;
    std::vector<BindingEntry> bindings;
    std::unordered_map<std::string, std::vector<std::pair<UiEventKind, UiEventHandler>>> handlers;

    std::uint64_t next_key{1};
    bool layout_dirty{true};
    bool render_dirty{true};
    LayoutSize last_viewport{0.0, 0.0};
    LayoutFrame cached_layout{};
    std::uint64_t layout_passes{0};

    std::string hovered_id;
    std::string pressed_id;
    std::string focused_id;
    std::string captured_id;

    void rebuildIndex() {
        id_index.clear();
        for (std::size_t i = 0; i < elements.size(); ++i) {
            id_index[elements[i].spec.id] = i;
        }
    }

    ElementRecord* findElem(std::string_view id) {
        const auto it = id_index.find(std::string(id));
        return (it != id_index.end()) ? &elements[it->second] : nullptr;
    }

    const ElementRecord* findElem(std::string_view id) const {
        const auto it = id_index.find(std::string(id));
        return (it != id_index.end()) ? &elements[it->second] : nullptr;
    }

    void emit(const UiEvent& ev) {
        const auto it = handlers.find(ev.element_id);
        if (it == handlers.end()) return;
        // 콜백 중 핸들러 변경에 안전하도록 복사본 순회.
        auto copy = it->second;
        for (const auto& [kind, fn] : copy) {
            if (kind == ev.kind && fn) fn(ev);
        }
    }

    Result<void> syncComponentTree() {
        if (elements.empty()) return {};
        std::vector<ComponentSpec> specs;
        specs.reserve(elements.size());
        for (const auto& elem : elements) {
            ComponentSpec cs{};
            cs.type = static_cast<ComponentType>(static_cast<std::uint32_t>(elem.spec.kind) + 1u);
            cs.key = elem.stable_key;
            if (!elem.spec.parent_id.empty()) {
                if (const auto* parent = findElem(elem.spec.parent_id)) {
                    cs.parent_index = static_cast<std::size_t>(parent - elements.data());
                }
            }
            specs.push_back(cs);
        }
        auto rev = tree->commit(specs);
        if (!rev) return std::unexpected(rev.error());
        auto snap = tree->snapshot();
        if (!snap || snap->components.size() != elements.size()) {
            return std::unexpected(ErrorCode::evaluation_failed);
        }
        for (std::size_t i = 0; i < elements.size(); ++i) {
            elements[i].handle = snap->components[i].handle;
        }
        return {};
    }

    void syncSemanticNode(const ElementRecord& elem) {
        SemanticNodeSpec s{};
        s.id = elem.semantic_id;
        if (!elem.spec.parent_id.empty()) {
            if (const auto* p = findElem(elem.spec.parent_id)) {
                s.parent_id = p->semantic_id;
            }
        }
        s.component = elem.handle;
        s.role = toSemanticRole(elem.spec.kind);
        s.name = elem.spec.text.empty() ? elem.spec.id : elem.spec.text;
        s.bounds = elem.arranged_bounds;
        SemanticState st = SemanticState::none;
        if (elem.spec.enabled) st = st | SemanticState::enabled;
        if (elem.spec.id == focused_id) st = st | SemanticState::focused;
        if (elem.spec.checked) st = st | SemanticState::checked;
        s.state = st;
        s.actions = elem.spec.focusable
            ? (SemanticAction::focus | SemanticAction::invoke)
            : SemanticAction::none;
        (void)semantic->upsertNode(s);
    }

    ThemeControlState computeVisualState(const ElementRecord& elem) const noexcept {
        if (!elem.spec.enabled) return ThemeControlState::disabled;
        if (elem.spec.id == pressed_id) return ThemeControlState::pressed;
        if (elem.spec.id == hovered_id) return ThemeControlState::hover;
        if (elem.spec.id == focused_id) return ThemeControlState::focused;
        if (elem.spec.checked) return ThemeControlState::checked;
        return ThemeControlState::normal;
    }
};

UiControlHost::UiControlHost(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
UiControlHost::~UiControlHost() noexcept = default;

Result<std::unique_ptr<UiControlHost>> UiControlHost::create(
    std::shared_ptr<ThemeManager> theme_manager,
    std::shared_ptr<ControlTemplateRegistry> templates) {
    if (!theme_manager || !templates) return std::unexpected(ErrorCode::invalid_argument);
    auto tree = ComponentTree::create();
    auto sem = SemanticTree::create();
    if (!tree || !sem) return std::unexpected(ErrorCode::out_of_memory);
    auto impl = std::make_unique<Impl>();
    impl->theme_manager = std::move(theme_manager);
    impl->templates = std::move(templates);
    impl->tree = std::move(*tree);
    impl->semantic = std::move(*sem);
    return std::unique_ptr<UiControlHost>(new UiControlHost(std::move(impl)));
}

PropertyMetadataRegistry& UiControlHost::propertyRegistry() noexcept {
    return impl_->prop_registry;
}

Result<ComponentHandle> UiControlHost::createElement(UiElementSpec spec) {
    if (spec.id.empty() || impl_->id_index.contains(spec.id)) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (!spec.parent_id.empty() && !impl_->id_index.contains(spec.parent_id)) {
        return std::unexpected(ErrorCode::stale_handle);
    }
    ElementRecord rec{};
    rec.spec = std::move(spec);
    rec.stable_key = impl_->next_key++;
    rec.semantic_id = static_cast<SemanticNodeId>(rec.stable_key);
    rec.properties["text"] = StateValue{rec.spec.text};
    rec.properties["enabled"] = StateValue{rec.spec.enabled};
    rec.properties["checked"] = StateValue{rec.spec.checked};
    rec.properties["progress"] = StateValue{rec.spec.progress};

    impl_->elements.push_back(std::move(rec));
    impl_->rebuildIndex();

    if (auto sync = impl_->syncComponentTree(); !sync) {
        impl_->elements.pop_back();
        impl_->rebuildIndex();
        return std::unexpected(sync.error());
    }
    impl_->syncSemanticNode(impl_->elements.back());
    impl_->layout_dirty = true;
    impl_->render_dirty = true;
    return impl_->elements.back().handle;
}

Result<void> UiControlHost::destroyElement(std::string_view id) {
    const auto* target = impl_->findElem(id);
    if (!target) return std::unexpected(ErrorCode::stale_handle);

    // 서브트리 전체 수집 후 원자적 제거.
    std::vector<std::string> to_remove = {std::string(id)};
    for (std::size_t i = 0; i < to_remove.size(); ++i) {
        for (const auto& elem : impl_->elements) {
            if (elem.spec.parent_id == to_remove[i]) {
                to_remove.push_back(elem.spec.id);
            }
        }
    }
    auto isRemoved = [&](std::string_view eid) {
        return std::find(to_remove.begin(), to_remove.end(), eid) != to_remove.end();
    };

    for (const auto& elem : impl_->elements) {
        if (isRemoved(elem.spec.id)) {
            (void)impl_->semantic->removeNode(elem.semantic_id);
            impl_->handlers.erase(elem.spec.id);
        }
    }
    if (isRemoved(impl_->hovered_id)) impl_->hovered_id.clear();
    if (isRemoved(impl_->pressed_id)) impl_->pressed_id.clear();
    if (isRemoved(impl_->focused_id)) {
        impl_->focused_id.clear();
        impl_->semantic->clearFocus();
    }
    if (isRemoved(impl_->captured_id)) impl_->captured_id.clear();

    std::erase_if(impl_->bindings, [&](const BindingEntry& b) { return isRemoved(b.element_id); });
    std::erase_if(impl_->elements, [&](const ElementRecord& e) { return isRemoved(e.spec.id); });
    impl_->rebuildIndex();

    if (!impl_->elements.empty()) {
        if (auto sync = impl_->syncComponentTree(); !sync) return sync;
    }
    impl_->layout_dirty = true;
    impl_->render_dirty = true;
    return {};
}

std::size_t UiControlHost::elementCount() const noexcept {
    return impl_->elements.size();
}

std::optional<ComponentHandle> UiControlHost::componentHandleOf(std::string_view id) const {
    if (const auto* e = impl_->findElem(id)) return e->handle;
    return std::nullopt;
}

Result<void> UiControlHost::setProperty(std::string_view id, std::string_view prop_name, StateValue value) {
    auto* elem = impl_->findElem(id);
    if (!elem) return std::unexpected(ErrorCode::stale_handle);
    const auto meta = impl_->prop_registry.find(prop_name);
    if (meta) {
        if (meta->affects_layout) impl_->layout_dirty = true;
        if (meta->affects_render) impl_->render_dirty = true;
    } else {
        impl_->render_dirty = true;
    }

    elem->properties[std::string(prop_name)] = value;
    if (prop_name == "text") {
        if (const auto* s = std::get_if<std::string>(&value)) elem->spec.text = *s;
    } else if (prop_name == "enabled") {
        if (const auto* b = std::get_if<bool>(&value)) elem->spec.enabled = *b;
    } else if (prop_name == "checked") {
        if (const auto* b = std::get_if<bool>(&value)) elem->spec.checked = *b;
    } else if (prop_name == "progress") {
        if (const auto* d = std::get_if<double>(&value)) elem->spec.progress = *d;
    } else if (prop_name == "width") {
        if (const auto* d = std::get_if<double>(&value)) elem->spec.layout_style.preferred_width = *d;
    } else if (prop_name == "height") {
        if (const auto* d = std::get_if<double>(&value)) elem->spec.layout_style.preferred_height = *d;
    }
    impl_->syncSemanticNode(*elem);
    return {};
}

Result<StateValue> UiControlHost::getProperty(std::string_view id, std::string_view prop_name) const {
    const auto* elem = impl_->findElem(id);
    if (!elem) return std::unexpected(ErrorCode::stale_handle);
    if (const auto it = elem->properties.find(std::string(prop_name)); it != elem->properties.end()) {
        return it->second;
    }
    if (const auto meta = impl_->prop_registry.find(prop_name)) {
        return meta->default_value;
    }
    return std::unexpected(ErrorCode::invalid_argument);
}

Result<void> UiControlHost::bindProperty(
    std::string_view element_id,
    std::string_view prop_name,
    std::string_view field_name,
    BindingMode mode) {
    if (!impl_->findElem(element_id) || prop_name.empty() || field_name.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    impl_->bindings.push_back(BindingEntry{
        std::string(element_id), std::string(prop_name), std::string(field_name), mode});
    return {};
}

Result<std::size_t> UiControlHost::notifyFieldChanged(std::string_view field_name, const StateValue& value) {
    std::size_t updated = 0;
    for (const auto& b : impl_->bindings) {
        if (b.field_name == field_name) {
            if (auto res = setProperty(b.element_id, b.prop_name, value); res) {
                ++updated;
            }
        }
    }
    return updated;
}

Result<std::size_t> UiControlHost::mountGxmlPackage(
    const CompiledGxmlPackage& pkg,
    const std::unordered_map<std::string, bool>& bool_flags,
    const std::unordered_map<std::string, std::vector<std::string>>& repeat_lists) {
    auto eval = evaluateGxmlTemplates(pkg, bool_flags, repeat_lists, impl_->theme_manager->activeTheme());
    if (!eval) return std::unexpected(eval.error());

    std::string root_id;
    std::size_t created = 0;
    for (const auto& node : *eval) {
        UiElementSpec spec{};
        spec.id = node.id;
        spec.parent_id = root_id;
        spec.kind = tagToControlKind(node.tag);
        spec.class_name = node.class_name;
        spec.text = node.resolved_text;
        spec.layout_style.preferred_width = (root_id.empty()) ? 480.0 : 180.0;
        spec.layout_style.preferred_height = (root_id.empty()) ? 320.0 : 36.0;
        if (root_id.empty()) {
            spec.layout_style.kind = LayoutKind::column;
            spec.layout_style.gap = 8.0;
            spec.layout_style.padding = LayoutInsets{12.0, 12.0, 12.0, 12.0};
            spec.focusable = false;
        }
        auto h = createElement(std::move(spec));
        if (!h) return std::unexpected(h.error());
        if (root_id.empty()) root_id = node.id;
        ++created;
    }
    return created;
}

Result<LayoutFrame> UiControlHost::layout(LayoutSize viewport) {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width <= 0.0 || viewport.height <= 0.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (!impl_->layout_dirty &&
        impl_->last_viewport.width == viewport.width &&
        impl_->last_viewport.height == viewport.height) {
        return impl_->cached_layout;
    }
    if (impl_->elements.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    auto snap = impl_->tree->snapshot();
    if (!snap) return std::unexpected(snap.error());

    std::vector<LayoutNode> lnodes;
    lnodes.reserve(impl_->elements.size());
    for (std::size_t i = 0; i < impl_->elements.size(); ++i) {
        LayoutNode ln{};
        ln.component = impl_->elements[i].handle;
        ln.style = impl_->elements[i].spec.layout_style;
        if (i == 0) {
            if (!ln.style.preferred_width) ln.style.preferred_width = viewport.width;
            if (!ln.style.preferred_height) ln.style.preferred_height = viewport.height;
        }
        lnodes.push_back(ln);
    }
    auto measured = measureLayout(*snap, lnodes);
    if (!measured) return std::unexpected(measured.error());
    auto arranged = arrangeLayout(*measured);
    if (!arranged) return std::unexpected(arranged.error());

    const auto boxes = arranged->boxes();
    for (std::size_t i = 0; i < impl_->elements.size() && i < boxes.size(); ++i) {
        impl_->elements[i].arranged_bounds = boxes[i].bounds;
        impl_->syncSemanticNode(impl_->elements[i]);
    }
    impl_->cached_layout = *arranged;
    impl_->last_viewport = viewport;
    impl_->layout_dirty = false;
    ++impl_->layout_passes;
    return impl_->cached_layout;
}

std::uint64_t UiControlHost::layoutPassCount() const noexcept {
    return impl_->layout_passes;
}

Result<DisplayList> UiControlHost::buildDisplayListForViewport(LayoutSize viewport, FontId font_id) {
    auto frame = layout(viewport);
    if (!frame) return std::unexpected(frame.error());

    const ThemeProfile active = impl_->theme_manager->activeTheme();
    std::vector<std::vector<DrawCommand>> draw_storage;
    draw_storage.reserve(impl_->elements.size());
    std::vector<RenderNode> rnodes;
    rnodes.reserve(impl_->elements.size());
    for (const auto& elem : impl_->elements) {
        ControlTemplateRenderContext ctx{};
        ctx.kind = elem.spec.kind;
        ctx.bounds = LayoutRect{0.0, 0.0, elem.arranged_bounds.width, elem.arranged_bounds.height};
        ctx.label = elem.spec.text;
        ctx.icon_key = elem.spec.icon_name;
        ctx.state = impl_->computeVisualState(elem);
        ctx.checked = elem.spec.checked;
        ctx.progress_ratio = elem.spec.progress;
        ctx.font = font_id;
        auto draws = impl_->templates->renderControl(
            active, ctx, "graphics.icons.default", ThemeDensity::comfortable, EffectQuality::high);
        if (!draws) return std::unexpected(draws.error());
        draw_storage.push_back(std::move(*draws));
        rnodes.push_back(RenderNode{elem.handle, false, draw_storage.back(), {}});
    }
    impl_->render_dirty = false;
    return buildDisplayList(*frame, rnodes);
}

std::optional<std::string> UiControlHost::hitTest(double x, double y) const {
    // 역-페인트 순서(가장 나중에 그려진 최상위 요소 우선).
    for (auto it = impl_->elements.rbegin(); it != impl_->elements.rend(); ++it) {
        if (containsPoint(it->arranged_bounds, x, y)) {
            return it->spec.id;
        }
    }
    return std::nullopt;
}

void UiControlHost::onEvent(std::string_view element_id, UiEventKind kind, UiEventHandler handler) {
    impl_->handlers[std::string(element_id)].emplace_back(kind, std::move(handler));
}

Result<void> UiControlHost::dispatchPointerMove(double x, double y) {
    const std::string target_id = !impl_->captured_id.empty()
        ? impl_->captured_id
        : hitTest(x, y).value_or(std::string{});
    if (target_id != impl_->hovered_id) {
        if (!impl_->hovered_id.empty()) {
            impl_->emit(UiEvent{UiEventKind::hover_leave, impl_->hovered_id, x, y, 0, KeyModifiers::none, std::nullopt});
        }
        impl_->hovered_id = target_id;
        if (!impl_->hovered_id.empty()) {
            impl_->emit(UiEvent{UiEventKind::hover_enter, impl_->hovered_id, x, y, 0, KeyModifiers::none, std::nullopt});
        }
        impl_->render_dirty = true;
    }
    return {};
}

Result<void> UiControlHost::dispatchPointerDown(double x, double y) {
    const auto hit = hitTest(x, y);
    if (!hit) return {};
    auto* elem = impl_->findElem(*hit);
    if (!elem || !elem->spec.enabled) return {};
    impl_->pressed_id = elem->spec.id;
    impl_->captured_id = elem->spec.id;
    if (elem->spec.focusable) {
        (void)setFocus(elem->spec.id);
    }
    impl_->render_dirty = true;
    return {};
}

Result<void> UiControlHost::dispatchPointerUp(double x, double y) {
    const std::string active_id = impl_->captured_id;
    impl_->captured_id.clear();
    impl_->pressed_id.clear();
    impl_->render_dirty = true;

    if (active_id.empty()) return {};
    auto* elem = impl_->findElem(active_id);
    if (!elem || !elem->spec.enabled) return {};
    if (containsPoint(elem->arranged_bounds, x, y)) {
        if (elem->spec.kind == TemplateControlKind::check_box) {
            elem->spec.checked = !elem->spec.checked;
            elem->properties["checked"] = StateValue{elem->spec.checked};
            impl_->syncSemanticNode(*elem);
            impl_->emit(UiEvent{UiEventKind::value_changed, elem->spec.id, x, y, 0, KeyModifiers::none, StateValue{elem->spec.checked}});
        }
        impl_->emit(UiEvent{UiEventKind::click, elem->spec.id, x, y, 0, KeyModifiers::none, std::nullopt});
    }
    return {};
}

Result<void> UiControlHost::dispatchKeyDown(KeyCode key, KeyModifiers modifiers) {
    if (key == kTabKey) {
        const bool forward = (static_cast<unsigned>(modifiers) & static_cast<unsigned>(KeyModifiers::shift)) == 0u;
        auto next = impl_->semantic->navigateFocus(forward);
        if (!next) return std::unexpected(next.error());
        if (next->has_value()) {
            for (const auto& elem : impl_->elements) {
                if (elem.semantic_id == **next) {
                    (void)setFocus(elem.spec.id);
                    break;
                }
            }
        }
        return {};
    }
    if (impl_->focused_id.empty()) return {};
    auto* elem = impl_->findElem(impl_->focused_id);
    if (!elem || !elem->spec.enabled) return {};

    impl_->emit(UiEvent{UiEventKind::key_down, elem->spec.id, 0.0, 0.0, key, modifiers, std::nullopt});
    if (key == kEnterKey || key == kSpaceKey) {
        if (elem->spec.kind == TemplateControlKind::check_box) {
            elem->spec.checked = !elem->spec.checked;
            elem->properties["checked"] = StateValue{elem->spec.checked};
            impl_->syncSemanticNode(*elem);
            impl_->emit(UiEvent{UiEventKind::value_changed, elem->spec.id, 0.0, 0.0, key, modifiers, StateValue{elem->spec.checked}});
        }
        impl_->emit(UiEvent{UiEventKind::click, elem->spec.id, 0.0, 0.0, key, modifiers, std::nullopt});
    }
    return {};
}

Result<void> UiControlHost::setFocus(std::string_view id) {
    auto* elem = impl_->findElem(id);
    if (!elem || !elem->spec.enabled || !elem->spec.focusable) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (impl_->focused_id == elem->spec.id) return {};
    const std::string prev = impl_->focused_id;
    impl_->focused_id = elem->spec.id;
    (void)impl_->semantic->setFocus(elem->semantic_id);
    if (!prev.empty()) {
        if (auto* pe = impl_->findElem(prev)) impl_->syncSemanticNode(*pe);
        impl_->emit(UiEvent{UiEventKind::focus_lost, prev, 0.0, 0.0, 0, KeyModifiers::none, std::nullopt});
    }
    impl_->syncSemanticNode(*elem);
    impl_->emit(UiEvent{UiEventKind::focus_gained, elem->spec.id, 0.0, 0.0, 0, KeyModifiers::none, std::nullopt});
    impl_->render_dirty = true;
    return {};
}

std::string UiControlHost::focusedElementId() const {
    return impl_->focused_id;
}

std::string UiControlHost::capturedElementId() const {
    return impl_->captured_id;
}

ThemeControlState UiControlHost::visualStateOf(std::string_view id) const {
    if (const auto* elem = impl_->findElem(id)) return impl_->computeVisualState(*elem);
    return ThemeControlState::normal;
}

SemanticSnapshot UiControlHost::semanticSnapshot() const {
    return impl_->semantic->snapshot();
}

} // namespace graphics_ui::core
