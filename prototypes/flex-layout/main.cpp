#include "directwrite.hpp"
#include "recording.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace flex = graphics_ui::flex_layout;
namespace wire = graphics_ui::prototype_contract::detail;
using namespace flex;
using Clock = std::chrono::steady_clock;
#ifdef GUI_FLEX_COUNTS
inline constexpr bool instrumented = true;
#else
inline constexpr bool instrumented = false;
#endif

void require(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}

Tree box(std::string id, int width, int height, int basis = -1, int grow = 0, int shrink = 1) {
    Node n;
    n.id = std::move(id);
    if (width >= 0) n.width.preferred = Length::dip(width);
    if (height >= 0) n.height.preferred = Length::dip(height);
    if (basis >= 0) n.basis = Length::dip(basis);
    n.grow = grow;
    n.shrink = shrink;
    return node(std::move(n));
}

Tree label(std::string id, std::string text, int size = 16) {
    Node n;
    n.id = std::move(id);
    n.kind = Kind::text;
    n.text = std::move(text);
    n.font_size = size;
    return node(std::move(n));
}

Node container(std::string id, Kind kind, std::vector<Tree> children) {
    Node n;
    n.id = std::move(id);
    n.kind = kind;
    n.children = std::move(children);
    return n;
}

void boxes(std::ostream& out, const std::vector<Box>& all) {
    wire::array(out, all, [&](const Box& b) {
        out << '[';
        wire::string(out, b.id);
        out << ',' << b.x << ',' << b.y << ',' << b.width << ',' << b.height
            << ',' << b.baseline << ',' << b.overflow_x << ',' << b.overflow_y << ']';
    });
}

void counts(std::ostream& out, Counts c) {
    if constexpr (instrumented) {
        out << '[' << c.layout_misses << ',' << c.layout_hits << ',' << c.intrinsic_misses
            << ',' << c.intrinsic_hits << ',' << c.font_calls << ',' << c.evictions << ']';
    } else {
        out << "null";
    }
}

void metrics(std::ostream& out, TextMetrics m) {
    out << '[' << m.width << ',' << m.height << ',' << m.baseline << ',' << m.min_width << ',' << m.lines << ']';
}

void geometry(Engine& engine) {
    const auto a = box("a", 40, 20, -1, 1);
    const auto b = box("b", 30, 30, -1, 2);
    const auto c = box("c", 30, 40, -1, 1);
    auto run = [&](const char* name, Node input, Offer offer, bool first = false) {
        const auto root = node(std::move(input));
        validate(root);
        if (!first) std::cout << ',';
        wire::string(std::cout, name);
        std::cout << ':';
        boxes(std::cout, record(engine.solve(root, offer)));
    };
    auto grow = container("root", Kind::row, {replace(a, "a", [](Node& n) { n.width.max = 50; }), b, c});
    grow.padding = 10;
    grow.gap = 10;
    grow.align = Align::center;
    run("grow", grow, {{200, 80}, true, true}, true);

    auto shrink = container("root", Kind::row, {
        replace(box("a", 60, 20), "a", [](Node& n) { n.width.min = 55; }),
        box("b", 40, 25), box("c", 30, 30)});
    shrink.gap = 5;
    run("shrink", shrink, {{100, 50}, true, true});

    auto wrap = container("root", Kind::row, {box("a", 70, 20), box("b", 50, 30), box("c", 50, 15)});
    wrap.wrap = true;
    wrap.gap = 10;
    wrap.justify = Justify::end;
    wrap.align = Align::end;
    run("wrap", wrap, {{110, 100}, true, false});

    auto first = replace(box("a", -1, 15), "a", [](Node& n) {
        n.width.preferred = Length::percent(50);
        n.height.min = 50;
        n.basis = Length::percent(25);
    });
    auto column = container("root", Kind::column, {first, box("b", 30, 30, 70)});
    column.padding = 10;
    column.gap = 5;
    run("percent", column, {{120, 200}, true, true});

    auto grid = container("root", Kind::grid, {box("a", 10, 10), box("b", 10, 20), box("c", 10, 15)});
    grid.columns = 2;
    grid.gap = 2;
    grid.padding = 3;
    run("grid", grid, {{101, 100}, true, false});

    auto inner = container("inner", Kind::column, {box("a", -1, 20), box("b", -1, 10, -1, 1)});
    inner.basis = Length::dip(70);
    inner.align = Align::stretch;
    inner.padding = 2;
    inner.gap = 3;
    auto outer = container("root", Kind::row, {node(inner), replace(box("c", 50, 10), "c", [](Node& n) { n.align_self = Align::end; })});
    outer.padding = 5;
    outer.gap = 4;
    outer.align = Align::stretch;
    run("nested", outer, {{150, 100}, true, true});

    auto large = replace(box("a", 80, 15, 80, 0, 0), "a", [](Node& n) { n.height.min = 40; });
    auto overflow = container("root", Kind::grid, {large, box("b", 15, 12)});
    overflow.columns = 2;
    overflow.gap = 4;
    overflow.children[0] = replace(large, "a", [](Node& n) { n.width.min = 80; });
    run("overflow", overflow, {{50, 30}, true, true});

    auto spaced = container("root", Kind::row, {box("a", 10, 5), box("b", 10, 5), box("c", 10, 5)});
    spaced.justify = Justify::space_between;
    run("space", spaced, {{57, 20}, true, true});

    auto limited = replace(label("a", "Text that wraps"), "a", [](Node& n) {
        n.width.min = 12;
        n.width.max = 25;
        n.height.min = 10;
        n.height.max = 10;
    });
    auto zero = container("root", Kind::row, {limited});
    run("text_limit", zero, {{0, 0}, true, true});
}

void check_fonts(const std::shared_ptr<const Fonts>& fonts) {
    const auto narrow = fonts->measure("iiiiiiii", "Segoe UI", 16, limit, false);
    const auto wide = fonts->measure("WWWWWWWW", "Segoe UI", 16, limit, false);
    const auto korean = fonts->measure("한글 레이아웃", "Malgun Gothic", 18, limit, false);
    const auto plain = fonts->measure("Real words fit on a wide line", "Segoe UI", 16, limit, false);
    const auto wrapped = fonts->measure("Real words fit on a wide line", "Segoe UI", 16, 65, true);
    const auto other = fonts->measure("WWWWWWWW", "Consolas", 16, limit, false);
    const auto bigger = fonts->measure("WWWWWWWW", "Segoe UI", 24, limit, false);
    require(narrow.width < wide.width && korean.width > 0 && korean.lines == 1 && other.width != wide.width, "Actual font advance difference missing");
    require(plain.min_width > 0 && plain.min_width < plain.width && wrapped.lines > 1 && wrapped.height > plain.height, "Actual font wrapping difference missing");
    require(bigger.width > wide.width && bigger.baseline > wide.baseline, "Actual font size difference missing");
    require(fonts->measure("", "Segoe UI", 16, 0, true).width == 0, "Empty text measurement differs");
    bool missing = false;
    try {
        (void)fonts->measure("A", "GraphicsUI Missing Family XXX", 16, 80, true);
    } catch (const std::invalid_argument&) {
        missing = true;
    }
    require(missing, "Missing family was accepted");
    auto root = container("column", Kind::column, {label("text", "Real words fit on a wide line")});
    root.align = Align::stretch;
    auto tree = node(std::move(root));
    validate(tree);
    Engine column(fonts, true);
    const auto narrow_column = record(column.solve(tree, {{65, 700}, true, false}));
    const auto wide_column = record(column.solve(tree, {{500, 700}, true, false}));
    require(narrow_column.at(1).height == wrapped.height && narrow_column.at(0).height == wrapped.height
        && wide_column.at(1).height == plain.height && wide_column.at(0).height == plain.height,
        "Column auto basis did not track width-dependent text height");
    std::cout << '[';
    bool first = true;
    for (auto m : {narrow, wide, korean, plain, wrapped, other, bigger}) {
        if (!first) std::cout << ',';
        first = false;
        metrics(std::cout, m);
    }
    std::cout << ']';
}

Tree workload(int size) {
    auto grid = container("root", Kind::grid, {});
    grid.columns = 4;
    grid.gap = 8;
    grid.padding = 8;
    for (int i = 0; i < size; ++i) {
        const auto id = "card" + std::to_string(i);
        auto title = label(id + ".title", "설정 " + std::to_string(i) + " • Device metrics and handles");
        auto side = box(id + ".mark", 18, 20);
        auto row = container(id, Kind::row, {replace(title, title->id, [](Node& n) { n.grow = 1; }), side});
        row.align = Align::baseline;
        row.gap = 6;
        row.padding = 4;
        grid.children.push_back(node(std::move(row)));
    }
    return node(std::move(grid));
}

inline constexpr std::string_view events[] = {
    "initial", "idle", "idle_again", "text", "hide", "show", "reorder", "resize", "grid",
    "font_style", "font_generation", "remove", "reinsert", "replace_same_id", "reject_edit", "reject_font", "retry"
};

bool mutate(Tree& root, Offer& offer, std::string_view event) {
    Tree next;
    if (event == "text") next = replace(root, "card0.title", [](Node& n) {
        n.text += " long updated text spanning additional lines";
    });
    if (event == "hide" || event == "show") next = replace(root, "card1", [&](Node& n) { n.visible = event == "show"; });
    if (event == "reorder") next = replace(root, "root", [](Node& n) { std::reverse(n.children.begin(), n.children.end()); });
    if (event == "resize") offer.size = {440, 240};
    if (event == "grid") next = replace(root, "root", [](Node& n) { n.columns = 3; n.gap = 11; });
    if (event == "font_style") next = replace(root, "card0.title", [](Node& n) { n.font_size = 23; n.family = "Malgun Gothic"; });
    if (event == "remove") next = replace(root, "root", [](Node& n) { n.children.pop_back(); });
    if (event == "reinsert") next = replace(root, "root", [](Node& n) {
        auto row = container("card0", Kind::row, {label("card0.title", "A short title"), box("card0.mark", 18, 20)});
        row.align = Align::baseline;
        row.gap = 6;
        row.padding = 4;
        n.children.push_back(node(std::move(row)));
    });
    if (event == "replace_same_id") next = replace(root, "root", [](Node& n) {
        auto& item = n.children.front();
        const auto title_id = item->children.front()->id;
        item = replace(item, title_id, [](Node& title) { title.text = "new content under reused ID"; });
    });
    if (event == "reject_edit") next = replace(root, "card0", [](Node& n) { n.width.min = 120; n.width.max = 20; });
    if (event == "reject_font") next = replace(root, "card0.title", [](Node& n) { n.family = "GraphicsUI Missing Family XXX"; });
    try {
        validate(next ? next : root);
    } catch (const std::invalid_argument&) {
        if (event != "reject_edit") throw;
        return false;
    }
    if (next) root = std::move(next);
    return true;
}

std::uint64_t fingerprint(const std::vector<Box>& all) {
    std::uint64_t hash = 14695981039346656037ull;
    auto byte = [&](unsigned char c) { hash = (hash ^ c) * 1099511628211ull; };
    for (const auto& b : all) {
        for (unsigned char c : b.id) byte(c);
        byte(0);
        for (int value : {b.x, b.y, b.width, b.height, b.baseline, b.overflow_x, b.overflow_y}) {
            const auto bits = static_cast<std::uint32_t>(value);
            for (int shift = 0; shift < 32; shift += 8) byte(static_cast<unsigned char>(bits >> shift));
        }
    }
    return hash;
}

double elapsed(Clock::time_point start) { return std::chrono::duration<double, std::micro>(Clock::now() - start).count(); }

void cycles(bool cached, int size, bool check) {
    const auto fonts = directwrite_fonts();
    const auto alternate = directwrite_fonts();
    Engine engine(fonts, cached);
    std::cout << "{\"instrumented\":" << (instrumented ? "true" : "false")
              << ",\"policy\":\"" << (cached ? "cached" : "full") << "\",\"size\":" << size << ',';
    if (check) {
        std::cout << "\"fixed\":{";
        geometry(engine);
        std::cout << "},\"fonts\":";
        check_fonts(fonts);
        std::cout << ',';
    }
    std::cout << "\"cycles\":[";
    const int total = check ? 1 : 8;
    for (int i = 0; i < total; ++i) {
        if (i) std::cout << ',';
        auto root = workload(size);
        validate(root);
        Offer offer{{900, 700}, true, true};
        engine.set_fonts(fonts);
        std::vector<Box> initial, previous;
        std::shared_ptr<const Geometry> initial_layout;
        std::cout << "{\"warmup\":" << (!check && i < 2 ? "true" : "false") << ",\"events\":[";
        unsigned index = 0;
        for (auto event : events) {
            if (index++) std::cout << ',';
            const auto before = root;
            const auto start = Clock::now();
            auto staged = root;
            auto next_offer = offer;
            const bool valid = mutate(staged, next_offer, event);
            if (event == "font_generation") engine.set_fonts(alternate);
            const double change = elapsed(start);
            const auto solve_start = Clock::now();
            std::shared_ptr<const Geometry> result;
            bool rejected = !valid;
            Counts observed;
            if (valid) {
                try {
                    result = engine.solve(staged, next_offer);
                    root = std::move(staged);
                    offer = next_offer;
                } catch (const std::invalid_argument&) {
                    if (event != "reject_font") throw;
                    rejected = true;
                    require(engine.entries() == 0, "Failed solve published cache");
                }
                observed = engine.counts();
            }
            const double solve = elapsed(solve_start);
            const auto record_start = Clock::now();
            const auto current = rejected ? previous : record(result);
            const double flatten = elapsed(record_start);
            require(rejected == (event == "reject_edit" || event == "reject_font"), "Unexpected edit result");
            if (rejected) require(root == before && current == previous, "Failed edit changed layout");
            if (event == "initial") { initial = current; initial_layout = result; }
            if (event == "idle" || event == "idle_again" || event == "font_generation" || event == "retry")
                require(current == previous, "Identical input produced different geometry");
            if (check) require(record(initial_layout) == initial, "Retained geometry changed");
            std::cout << "{\"event\":";
            wire::string(std::cout, event);
            std::cout << ",\"rejected\":" << (rejected ? "true" : "false") << ",\"boxes\":" << current.size()
                      << ",\"digest\":\"" << std::hex << fingerprint(current) << std::dec
                      << "\",\"entries\":" << engine.entries() << ",\"counts\":";
            counts(std::cout, observed);
            std::cout << ",\"us\":[" << change << ',' << solve << ',' << flatten << ']';
            if (check) {
                std::cout << ",\"geometry\":";
                boxes(std::cout, current);
            }
            std::cout << '}';
            previous = current;
        }
        // Keep the geometry and cache while releasing the entire source tree.
        const std::weak_ptr<const Node> root_witness = root;
        const std::weak_ptr<const Node> child_witness = root->children.front()->children.front();
        root.reset();
        require(root_witness.expired() && child_witness.expired(), "Cache retained the source tree");
        engine.clear();
        require(engine.entries() == 0 && record(initial_layout) == initial, "Final cache or snapshot balance differs");
        std::cout << "],\"released\":true}";
    }
    std::cout << "]}\n";
}

void tracks() {
    int space{}, count{};
    bool first = true;
    std::cout << '[';
    while (std::cin >> space >> count) {
        require(count > 0 && count <= 4096, "Invalid track count");
        std::vector<Track> values(count);
        for (auto& v : values)
            require(bool(std::cin >> v.base >> v.min >> v.max >> v.grow >> v.shrink), "Incomplete track");
        if (!first) std::cout << ',';
        first = false;
        wire::array(std::cout, distribute(values, space), [](int v) { std::cout << v; });
    }
    std::cout << "]\n";
}

int main(int argc, char** argv) try {
    std::cout << std::setprecision(12);
    if (argc == 2 && std::string_view(argv[1]) == "--tracks") { tracks(); return 0; }
    require(argc == 3 || argc == 4, "Usage: <full|cached> <16|64|256> [--check]");
    const std::string_view policy = argv[1];
    require(policy == "full" || policy == "cached", "Invalid layout policy");
    const int size = std::stoi(argv[2]);
    require(size == 16 || size == 64 || size == 256, "Invalid layout workload size");
    const bool check = argc == 4;
    require(!check || std::string_view(argv[3]) == "--check", "Invalid layout option");
    require(check || !instrumented, "Use the counter-free target for timing");
    cycles(policy == "cached", size, check);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
