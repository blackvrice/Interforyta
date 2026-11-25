#include "binding_debug_probe.hpp"
#include "layout_debug_probe.hpp"

#include <cstdlib>
#include <limits>
#include <locale>
#include <sstream>
#include <thread>

namespace {
using namespace graphics_ui::example;

void run(std::istream& input, std::ostream& output) {
    Settings settings;
    ComponentInspector inspector;
    settings.captureLayoutDiagnostics(true);
    double width = 340, height = 260;
    const auto reload = [&] {
        settings.render(width, height);
        checked(inspector.refresh(settings.tree(), &settings.frame()), "capture Settings components");
    };
    reload();
    output << "tree | select generation | pick x y | clear | resize width height | name \"value\" | remove-save | restore-save | layout-probe | binding-probe | quit\n";
    writeSettingsInspection(output, inspector, settings);
    for (std::string line; std::getline(input, line);) {
        std::istringstream words(line);
        words.imbue(std::locale::classic());
        std::string command;
        if (!(words >> command)) continue;
        bool valid = true;
        const auto end = [&] { return (words >> std::ws).eof(); };
        if (command == "quit" && end()) break;
        if (command == "layout-probe" && end()) {
            layoutDebugProbe(output);
            continue;
        } else if (command == "binding-probe" && end()) {
            bindingDebugProbe(output);
            continue;
        } else if (command == "tree" && end()) {
            reload();
        } else if (command == "clear" && end()) {
            inspector.clearSelection();
        } else if ((command == "remove-save" || command == "restore-save") && end()) {
            settings.mount(command == "restore-save");
            reload();
        } else if (command == "name") {
            std::string name;
            valid = bool(words >> std::quoted(name)) && end();
            if (valid) valid = settings.performSemanticAction(settings.handle(Control::username), SemanticAction::set_text, std::move(name)).has_value();
            if (valid) reload();
        } else if (command == "select") {
            std::uint64_t generation{};
            valid = bool(words >> generation) && end();
            if (valid) {
                const auto nodes = inspector.components();
                const auto found = std::ranges::find_if(nodes, [&](const auto& node) { return node.component.handle.generation() == generation; });
                if (found == nodes.end()) { output << "Unknown generation\n"; continue; }
                checked(inspector.select(found->component.handle), "select Settings component");
            }
        } else if (command == "pick") {
            LayoutPoint point{};
            valid = bool(words >> point.x >> point.y) && end() && inspector.pick(point).has_value();
        } else if (command == "resize") {
            double next_width{}, next_height{};
            valid = bool(words >> next_width >> next_height) && end() && std::isfinite(next_width) &&
                std::isfinite(next_height) && next_width > 0 && next_height > 0;
            if (valid) {
                width = next_width;
                height = next_height;
                reload();
            }
        } else valid = false;
        if (valid) writeSettingsInspection(output, inspector, settings);
        else output << "Invalid command or arguments\n";
    }
    settings.close();
}

void verifyLiveSelection() {
    Settings settings, foreign;
    settings.render(340, 260);
    foreign.render(340, 260);
    ComponentInspector inspector;
    checked(inspector.refresh(settings.tree(), &settings.frame()), "capture live Settings");
    const auto volume = settings.handle(Control::volume), row = settings.handle(Control::row), save = settings.handle(Control::save);
    const auto* info = inspector.find(volume);
    require(info && info->parent_index && info->depth == 2 && info->layout_index &&
        inspector.components()[*info->parent_index].component.handle == row, "Inspector lost the Settings row hierarchy");
    require(checked(inspector.pick(settings.point(Control::volume)), "pick live volume") == volume && inspector.selection() == volume,
        "Inspector point selection did not reach the actual volume node");
    const auto revision = inspector.treeRevision();
    require(inspector.refresh(settings.tree(), &foreign.frame()) == std::unexpected(ErrorCode::stale_handle) &&
        inspector.select(foreign.handle(Control::volume)) == std::unexpected(ErrorCode::stale_handle) && inspector.selection() == volume &&
        inspector.treeRevision() == revision, "Same-revision foreign data replaced the inspected view");
    require(inspector.pick({std::numeric_limits<double>::infinity(), 0}) == std::unexpected(ErrorCode::invalid_argument) &&
        inspector.selection() == volume, "An invalid point modified selection");
    Result<void> other_thread;
    std::thread other([&] { other_thread = inspector.refresh(settings.tree(), &settings.frame()); });
    other.join();
    require(other_thread == std::unexpected(ErrorCode::wrong_thread) && inspector.selection() == volume, "Wrong-thread capture changed the view");
    require(!checked(inspector.pick({-1, -1}), "pick outside frame") && !inspector.selection(), "Empty space kept selection");
    checked(inspector.select(save), "select mounted Save");
    const auto old_layout = *inspector.layout();
    settings.render(340, 145);
    checked(inspector.refresh(settings.tree(), &settings.frame()), "capture clipped Settings");
    const auto& clipped = inspector.layout()->boxes()[*inspector.find(save)->layout_index];
    require(inspector.treeRevision() == revision && inspector.selection() == save && clipped.hit_bounds.height < clipped.bounds.height &&
        old_layout.boxes()[*inspector.find(save)->layout_index].hit_bounds != clipped.hit_bounds &&
        checked(inspector.pick(settings.point(Control::save)), "pick clipped Save") != save,
        "Geometry changed at the same tree revision without updating inspection or hit testing");
    checked(inspector.select(save), "select clipped Save from tree");
    const auto detached = inspector;
    settings.mount(false);
    require(inspector.refresh(settings.tree(), &settings.frame()) == std::unexpected(ErrorCode::stale_handle) && inspector.selection() == save,
        "Rejected stale layout discarded the last consistent snapshot");
    settings.render(340, 260);
    checked(inspector.refresh(settings.tree(), &settings.frame()), "observe Save removal");
    require(inspector.components().size() == 9 && !inspector.find(save) && !inspector.selection(), "Unmounted node retained selection");
    settings.mount(true);
    settings.render(340, 260);
    const auto new_save = settings.handle(Control::save);
    checked(inspector.refresh(settings.tree(), &settings.frame()), "observe Save reinsertion");
    require(new_save != save && inspector.find(new_save) && !inspector.selection() &&
        inspector.select(save) == std::unexpected(ErrorCode::stale_handle) && inspector.components().size() == 10,
        "Reinserted key reused a retired selection");
    settings.close();
    checked(inspector.refresh(settings.tree()), "inspect closed tree");
    require(inspector.components().empty() && !inspector.layout() && !inspector.selection() && detached.find(save) &&
        detached.selection() == save && detached.layout(), "Closing the host invalidated an owned historical view");
    foreign.close();
}

void verifyHiddenSelection() {
    auto tree = checked(ComponentTree::create(), "create inspection tree");
    std::array<ComponentSpec, 2> spec{{{std::nullopt, 1, 0}, {0, 2, 1}}};
    checked(tree->commit(spec), "mount visible components");
    const auto initial = checked(tree->snapshot(), "snapshot visible components");
    const auto root = initial.components[0].handle, child = initial.components[1].handle;
    const std::array descriptors{box(root, LayoutKind::column, 20, 20), box(child, LayoutKind::leaf, 10, 10)};
    auto arrange = [&] {
        auto current = checked(tree->snapshot(), "snapshot inspection tree");
        return checked(arrangeLayout(checked(measureLayout(current, descriptors), "measure inspection tree")), "arrange inspection tree");
    };
    auto layout = arrange();
    ComponentInspector inspector;
    checked(inspector.refresh(*tree, &layout), "capture visible components");
    checked(inspector.select(child), "select visible child");
    spec[0].visible = false;
    checked(tree->commit(spec), "hide root");
    layout = arrange();
    checked(inspector.refresh(*tree, &layout), "capture hidden components");
    const auto* hidden = inspector.find(child);
    require(hidden && hidden->component.visible && !hidden->component.effectively_visible && !hidden->layout_index &&
        inspector.selection() == child && inspector.components().size() == 2 && layout.boxes().empty(), "Hidden descendant lost identity or retained geometry");
    checked(inspector.refresh(*tree), "capture without geometry");
    require(inspector.pick({0, 0}) == std::unexpected(ErrorCode::invalid_argument) && inspector.selection() == child,
        "Picking without geometry changed selection");
    spec[0].visible = true;
    checked(tree->commit(spec), "restore visibility");
    layout = arrange();
    checked(inspector.refresh(*tree, &layout), "capture restored components");
    require(inspector.selection() == child && checked(inspector.pick({1, 1}), "pick restored child") == child, "Restoring visibility changed generation");
    tree.reset();
    require(inspector.find(child) && inspector.layout() && inspector.selection() == child, "Inspector borrowed the destroyed tree");
}

void verify() {
    verifyLiveSelection();
    verifyHiddenSelection();
    std::istringstream script("select 10\nremove-save\nselect 10\nrestore-save\nselect 11\nresize 280 160\npick -1 -1\nselect nope\nquit\n");
    std::ostringstream transcript;
    run(script, transcript);
    const auto output = transcript.str();
    require(output.contains("Selection Save [10]") && output.contains("Unknown generation") && output.contains("Selection Save [11]") &&
        output.contains("Tree revision 3") && output.contains("Invalid command or arguments") && output.contains("Selection none"),
        "Interactive Settings inspector did not list, select, remove, remount or reject expired nodes");
    std::cout << "{\"component_inspector\":\"passed\",\"live_settings\":true,\"remount_generation_changed\":true,"
              << "\"hidden_selection\":true,\"wrong_thread_rejected\":true,\"interactive_commands\":true}\n";
}

void verifyLayout() {
    std::istringstream commands("select 10\nresize 180 145\ntree\nremove-save\nrestore-save\nlayout-probe\nquit\n");
    std::ostringstream transcript;
    run(commands, transcript);
    const auto output = transcript.str();
    require(output.contains("Layout rebuilt [viewport]") && output.contains("Layout reused\nLast rebuild [viewport]") &&
        output.contains("Layout rebuilt [tree]") && output.contains("Parent offer [0,") &&
        output.contains("Parent offer overrides local width limits") && output.contains("Intrinsic cache content offer changed") &&
        output.contains("Rejected invalid style on generation 2"), "Inspector did not explain the live frame and diagnostic fixture");
    Settings settings;
    settings.captureLayoutDiagnostics(true);
    settings.render(340, 260);
    require(settings.click(Control::language), "open Settings language popup");
    settings.render(340, 260);
    require(settings.lastLayoutUpdate().popup && settings.lastLayoutUpdate().rebuild(), "Inspector missed popup layout invalidation");
    settings.captureLayoutDiagnostics(false);
    settings.render(340, 260);
    require(!settings.layoutDiagnostics(), "Settings retained diagnostics after disabling capture");
    settings.close();
    std::cout << "{\"layout_debugger\":\"passed\",\"settings_frame_reuse\":true,\"constraints\":true,"
              << "\"cache_invalidation\":true,\"flex_final_offer\":true}\n";
}

void verifyBindings() {
    std::istringstream commands("select 10\nname \"\"\nremove-save\nname Guest\nrestore-save\nselect 11\nbinding-probe\nquit\n");
    std::ostringstream transcript;
    run(commands, transcript);
    const auto output = transcript.str();
    require(output.contains("username -> can_save [computed]\ncan_save -> Save [10] active\nSave eligibility true") &&
        output.contains("can_save -> Save [10] active\nSave eligibility false") &&
        output.contains("can_save -> component [10] retired target\nSave is unmounted") &&
        output.contains("can_save -> Save [11] active\nExpired subscription entries 1\nSave eligibility true"),
        "The live Settings inspector did not track value, connection, removal and remount");
    require(output.contains("alternate_name -> can_save [computed]") &&
        output.contains("Binding broken [missing active subscription for Save [3]]") &&
        output.contains("can_save -> Save [3] active") && output.contains("Expired subscription entries 1"),
        "The binding probe could not identify the changed source, broken target, repair and expired entry");
    std::cout << "{\"binding_inspector\":\"passed\",\"live_settings\":true,\"dynamic_dependencies\":true,"
              << "\"rejected_update_kept_graph\":true,\"retired_generation\":true,\"broken_path_repaired\":true,\"expired_entry\":true}\n";
}
} // namespace

int main(int argc, char** argv) try {
    std::cout.imbue(std::locale::classic());
    if (argc == 1) run(std::cin, std::cout);
    else if (argc == 2 && std::string_view(argv[1]) == "--verify") verify();
    else if (argc == 2 && std::string_view(argv[1]) == "--verify-layout") verifyLayout();
    else if (argc == 2 && std::string_view(argv[1]) == "--verify-bindings") verifyBindings();
    else throw std::runtime_error("Usage: gui_core_inspector [--verify|--verify-layout|--verify-bindings]");
    return EXIT_SUCCESS;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
}
