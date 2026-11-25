#include "core.generated.hpp"
#include "../../examples/headless/example.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <locale>
#include <thread>

namespace {
using namespace graphics_ui::example;
using Kind = DocumentKind;
using Relation = DocumentRelation;
using State = DocumentState;

Document authoredDocument() {
    Document doc;
    const auto add = [&](std::string id, std::optional<std::size_t> parent, Kind kind) -> DocumentNode& {
        auto& node = doc.nodes.emplace_back();
        node.id = std::move(id);
        node.parent = parent;
        node.type = kind;
        return node;
    };
    add("settings", {}, Kind::window).style.width = 280;
    add("main", 0, Kind::panel);
    auto& header = add("summary", 1, Kind::stack_panel);
    header.classes = {"featured"};
    header.template_ids = {"caption-card", "card-template"};
    add("mirror", 1, Kind::stack_panel).template_ids = {"card-template"};
    add("form", 1, Kind::grid);
    // A C++ author may supply siblings before descendants. Layout publishes paint order.
    add("summary/status", 2, Kind::text_block).text_field = "status";
    add("mirror/status", 3, Kind::text_block).text_field = "status";
    auto& name = add("username", 4, Kind::text_box);
    name.classes = {"field"};
    name.text_field = "username";
    name.command = "set_username";
    add("actions", 4, Kind::flex_panel).horizontal = true;
    auto& save = add("save", 8, Kind::button);
    save.text = "Save";
    save.enabled_field = "valid";
    save.command = "save";

    const auto rule = [&](std::initializer_list<DocumentSelectorPart> selector) -> DocumentStyle& {
        return doc.rules.emplace_back(std::vector(selector), DocumentStyle{}).style;
    };
    auto& root = rule({{{}, {}, {}, State::none, true}});
    root.background = RenderColor{24, 32, 48};
    root.color = RenderColor{205, 216, 239};
    root.font = 2;
    root.font_size = 14;
    auto& main = rule({{Kind::panel, "main", {}}});
    main.padding = LayoutInsets{12, 8, 12, 8};
    main.gap = 4;
    rule({{Kind::stack_panel, {}, {}}}).gap = 2;
    rule({{{}, {}, {"featured"}}, {Kind::text_block, {}, {}, State::none, false, Relation::descendant}}).color = RenderColor{85, 204, 255};
    rule({{{}, "caption-card", {}}, {Kind::text_block, {}, {}, State::none, false, Relation::child}}).color = RenderColor{249, 192, 122};
    rule({{{}, "username", {}}}).width = 208;
    auto& field = rule({{{}, {}, {"field"}}});
    field.width = 200;
    field.font_size = 15;
    auto& box = rule({{Kind::grid, {}, {}}, {Kind::text_box, {}, {"field"}, State::none, false, Relation::child}});
    box.height = 28;
    box.background = RenderColor{38, 56, 77};
    rule({{Kind::grid, {}, {}}, {Kind::text_box, {}, {"field"}, State::focus, false, Relation::child}}).background = RenderColor{65, 88, 115};
    auto& button = rule({{Kind::button, {}, {}}});
    button.width = 100;
    button.height = 28;
    button.background = RenderColor{48, 72, 128};
    rule({{Kind::button, {}, {}, State::hover}}).background = RenderColor{73, 107, 177};
    rule({{Kind::button, {}, {}, State::pressed}}).background = RenderColor{40, 69, 103};
    auto& inactive = rule({{Kind::button, {}, {}, State::disabled}});
    inactive.background = RenderColor{66, 70, 81};
    inactive.color = RenderColor{172, 180, 200};
    return doc;
}

struct Model {
    StateStore* store{};
    StateField username, valid, status, saves;

    Result<DocumentHost> attach(StateStore& source) {
        store = &source;
        username = checked(source.define(std::string("Guest"), [](const StateValue& value) {
            return std::get<std::string>(value) != "blocked";
        }), "define name");
        valid = checked(source.defineComputed(StateType::boolean, [this](const StateReader& reader) -> Result<StateValue> {
            const auto value = reader.read(username);
            if (!value) return std::unexpected(value.error());
            return !std::get<std::string>(*value).empty();
        }), "define validity");
        status = checked(source.defineComputed(StateType::text, [this](const StateReader& reader) -> Result<StateValue> {
            const auto name = reader.read(username), allowed = reader.read(valid);
            if (!name) return std::unexpected(name.error());
            if (!allowed) return std::unexpected(allowed.error());
            return std::get<bool>(*allowed) ? "Ready " + std::get<std::string>(*name) : std::string("Name required");
        }), "define status");
        saves = checked(source.define(std::int64_t{0}), "define save count");
        return DocumentHost{{{"username", username}, {"valid", valid}, {"status", status}},
            {{"set_username", DocumentCommand::Edit{[this](std::string_view name) -> Result<void> {
                const auto changed = store->transact(std::array{StateWrite{username, std::string(name)}});
                if (!changed) return std::unexpected(changed.error());
                return {};
            }}, "username"}, {"save", DocumentCommand::Invoke{[this]() -> Result<void> {
                const auto changed = store->transact(std::array{StateWrite{saves, count() + 1}});
                if (!changed) return std::unexpected(changed.error());
                return {};
            }}, {}}}};
    }

    std::int64_t count() const { return std::get<std::int64_t>(checked(store->read(saves), "read saves")); }
};

struct Frame {
    std::vector<LayoutBox> boxes;
    RenderRecording paint;
    std::int64_t saves;
};

std::vector<Frame> run(Document document, bool print) {
    Model model;
    auto session = checked(DocumentSession::create(std::move(document), [&](StateStore& state) { return model.attach(state); }), "mount document");
    std::vector<Frame> frames;
    MockRenderer renderer;
    const auto node = [&](std::string_view id) -> const LayoutBox& {
        const auto handle = checked(session->find(id), "find document id");
        const auto boxes = session->layout().boxes();
        const auto found = std::ranges::find(boxes, handle.value(), &LayoutBox::component);
        require(found != boxes.end(), "Missing arranged document node");
        return *found;
    };
    const auto capture = [&](std::string_view name, LayoutConstraints viewport = {}) {
        checked(session->render(viewport), "render Core document");
        checked(renderer.replay(session->display()), "replay Core document");
        const auto boxes = session->layout().boxes();
        if (print) snapshot(std::cout, name, session->layout(), *renderer.recording());
        frames.push_back({{boxes.begin(), boxes.end()}, *renderer.recording(), model.count()});
    };
    const auto point = [&](std::string_view id, PointerAction action) {
        const auto& bounds = node(id).hit_bounds;
        require(bounds.width > 1 && bounds.height > 1, "Input node is clipped away");
        return checked(session->pointer({action, 1, bounds.x + 1, bounds.y + 1, PointerButton::primary}), "route pointer").handled;
    };
    const auto click = [&](std::string_view id) { return point(id, PointerAction::down) && point(id, PointerAction::up); };
    const auto text = [&](std::string_view id, std::string_view value, RenderColor color, double em) {
        return std::ranges::any_of(renderer.recording()->draws(), [&](const RecordedDraw& recorded) {
            const auto* draw = std::get_if<DrawText>(&recorded.command);
            return draw && draw->utf8 == value && draw->color == color && draw->font == 2 && draw->em_size == em &&
                draw->bounds.y == node(id).bounds.y;
        });
    };
    const auto fill = [&](std::string_view id, RenderColor color) {
        return std::ranges::any_of(renderer.recording()->draws(), [&](const RecordedDraw& recorded) {
            const auto* draw = std::get_if<FillRect>(&recorded.command);
            return draw && draw->color == color && draw->bounds == node(id).bounds;
        });
    };

    capture("initial");
    const RenderColor inherited{205, 216, 239}, summary_ink{249, 192, 122};
    require(frames.back().boxes.size() == 10 && node("summary/status").component != node("mirror/status").component &&
        node("username").bounds.width == 208 && node("username").bounds.height == 28 &&
        text("summary/status", "Ready Guest", summary_ink, 14) && text("mirror/status", "Ready Guest", inherited, 14),
        "Expansion, layout, specificity or inheritance failed");
    require(click("username"), "TextBox did not receive input focus");
    capture("focused");
    require(fill("username", {65, 88, 115}), "Focus style did not follow the real input control");
    require(checked(session->editText("username", {TextEditAction::replace_all, ""}), "clear name"), "Name clear did not edit");
    capture("cleared");
    require(text("mirror/status", "Name required", inherited, 14) && fill("save", {66, 70, 81}) &&
        !point("save", PointerAction::down) && !point("save", PointerAction::up) && model.count() == 0,
        "Computed binding or disabled Save failed");

    require(!session->editText("username", {TextEditAction::replace_all, "blocked"}), "Host validator accepted rejected input");
    require(checked(session->editText("username", {TextEditAction::replace_all, "한글🙂"}), "edit Unicode name"), "Unicode name did not edit");
    capture("edited");
    require(text("username", "한글🙂", inherited, 15) && text("summary/status", "Ready 한글🙂", summary_ink, 14), "Bindings lost Unicode or style");

    require(point("save", PointerAction::down), "Save did not capture pointer");
    capture("pressed");
    require(fill("save", {40, 69, 103}) && model.count() == 0, "Pressed styling or activation timing failed");
    require(point("save", PointerAction::up), "Save did not activate on pointer release");
    capture("saved");
    require(fill("save", {73, 107, 177}) && model.count() == 1, "Command or hover style did not follow pointer release");
    checked(session->key({KeyAction::down, {enter_key}}), "activate focused Save with Enter");
    checked(session->key({KeyAction::down, {enter_key}, true}), "ignore repeat activation");
    capture("narrow", {{0, 156}, {}});
    require(model.count() == 2 && node("settings").bounds.width == 156 && node("username").bounds.width < 208 &&
        text("summary/status", "Ready 한글🙂", summary_ink, 14), "Viewport change lost state or did not resize layout");
    const auto bounds = node("username").bounds;
    const auto commands = session->display().commands();
    const std::vector<RenderCommand> last_display(commands.begin(), commands.end());
    require(session->render({{20, 10}, {}}) == std::unexpected(ErrorCode::invalid_argument) && node("username").bounds == bounds &&
        std::ranges::equal(session->display().commands(), last_display), "A rejected viewport corrupted the frame");
    Result<void> other;
    std::thread worker([&] { other = session->render(); });
    worker.join();
    require(other == std::unexpected(ErrorCode::wrong_thread), "Document session accepted a non-owner thread");
    return frames;
}

void compare(const std::vector<Frame>& generated, const std::vector<Frame>& native) {
    const auto same_box = [](const LayoutBox& left, const LayoutBox& right) {
        return left.parent_index == right.parent_index && left.bounds == right.bounds && left.overflow == right.overflow &&
            left.hit_bounds == right.hit_bounds;
    };
    require(generated.size() == native.size(), "Document paths published a different frame count");
    for (std::size_t index = 0; index < generated.size(); ++index) {
        const auto& first = generated[index];
        const auto& second = native[index];
        require(first.saves == second.saves && std::ranges::equal(first.boxes, second.boxes, same_box) &&
            std::ranges::equal(first.paint.draws(), second.paint.draws()), "GXML and C++ frames differ");
    }
}
} // namespace

int main() try {
    std::cout.imbue(std::locale::classic());
    const auto generated = run(graphics_ui::generated::document_settings(), true);
    compare(generated, run(authoredDocument(), false));
    auto invalid = authoredDocument();
    invalid.nodes.back().command = "set_username";
    Model model;
    const auto rejected = DocumentSession::create(std::move(invalid), [&](StateStore& state) { return model.attach(state); });
    require(rejected == std::unexpected(ErrorCode::invalid_argument), "C++ document accepted a mismatched command signature");
    std::cout << "{\"core_document\":\"passed\",\"matched_frames\":" << generated.size()
              << ",\"runtime_controls\":true,\"templates\":true,\"cascade_and_inheritance\":true}\n";
    return EXIT_SUCCESS;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
}
