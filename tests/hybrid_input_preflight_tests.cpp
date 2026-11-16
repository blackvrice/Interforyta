#include "app.hpp"
#include <iostream>
#include <sstream>
namespace h = graphics_ui::hybrid;
namespace pc = graphics_ui::prototype_contract;
namespace probe = graphics_ui::transaction_probe;
struct Model {
    int value{};
    void validate() const { if (value < 0 || value > 100) throw std::invalid_argument("Probe value range"); }
};
namespace graphics_ui::transaction_probe {
template<> struct PayloadTraits<Model> { static Payload describe(const Model&) { return {true,0,0,1}; } };
}
void check(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
std::string encode(const pc::Frame& frame) { std::ostringstream out; pc::detail::frame(out,frame); return out.str(); }
template<class F> void rejects(F operation) {
    bool caught = false; try { operation(); } catch (const std::invalid_argument&) { caught = true; }
    check(caught,"Expected typed input/description rejection");
}
void copies(std::uint64_t count) {
    check(probe::counters.attempts == count && probe::counters.copies == count && probe::counters.unclassified == 0,"Input boundary copy count differs");
}
#ifdef GUI_HYBRID_PREFLIGHT_INPUT
constexpr std::uint64_t rejected_copies = 0;
#else
constexpr std::uint64_t rejected_copies = 1;
#endif
template<class T> void type_matrix(const std::shared_ptr<h::Styles>& styles, const pc::Value& valid) {
    int calls = 0;
    h::View<Model> view(Model{},styles,[&](const auto&, const auto&) {
        // Displayed bool value deliberately differs from the declared event type in three cases.
        auto button = h::widget<Model>("typed","button",{0,0,100,32},"Typed",true,true,[&](Model& model,const pc::Value& value) {
            ++calls; (void)h::input_value<T>(value); model.value = 7;
        });
        return h::Description<Model>{"probe",100,100,true,{h::typed_input<T>(std::move(button))}};
    });
    probe::counters = {}; check(!view.handle("typed").send(std::string("bad")),"Unprepared input was not ignored"); copies(0);
    const auto initial = encode(view.frame(0,"initial")); check(view.typed_input_count() == 1,"Typed metadata missing");
    const std::vector<pc::Value> values{{},true,std::int64_t(7),std::string("valid")};
    for (const auto& wrong : values) if (wrong.index() != valid.index()) {
        auto current = view.handle("typed"); const auto before = calls; probe::counters = {};
        rejects([&] { (void)current.send(wrong); }); copies(rejected_copies);
        check(calls == before + static_cast<int>(rejected_copies) && view.model().value == 0 && encode(view.record_prepared()) == initial,"Wrong type invoked preflight callback or changed state/frame");
    }
    auto current = view.handle("typed"); probe::counters = {}; check(current.send(valid),"Valid typed event rejected"); copies(1);
    check(view.model().value == 7,"Valid event lost its value");
    probe::counters = {}; check(!current.send(valid),"Old model revision accepted"); copies(0);
    view.frame(1,"updated"); probe::counters = {}; check(!current.send(std::string("bad")) && !view.handle("absent").send(std::string("bad")),"Stale/missing input did not return false"); copies(0);
    auto movable = view.handle("typed"); auto moved = std::move(view); probe::counters = {}; check(movable.send(valid),"Moved owner lost event"); copies(1);
    moved.frame(2,"moved"); auto expired = moved.handle("typed");
    { auto temporary = std::move(moved); }
    probe::counters = {}; check(!expired.send(std::string("bad")),"Expired event threw/accepted a wrong type"); copies(0);
}
int main() try {
    auto styles = h::styles(GUI_HYBRID_DEFAULT_STYLE);
    type_matrix<std::monostate>(styles,{}); type_matrix<bool>(styles,true);
    type_matrix<std::int64_t>(styles,std::int64_t(7)); type_matrix<std::string>(styles,std::string("valid"));
    bool disabled = true, bad_metadata = false, missing_callback = false; int calls = 0;
    h::View<Model> view(Model{},styles,[&](const auto&,const auto&) {
        auto button = h::typed_input<std::int64_t>(h::widget<Model>("number","button",{0,0,100,32},"Number",{},!disabled,
            [&](Model& model,const pc::Value& value) { ++calls; model.value = static_cast<int>(h::input_value<std::int64_t>(value)); }));
        if (bad_metadata) button.input_type = std::variant_size_v<pc::Value>;
        if (missing_callback) button.input = {};
        return h::Description<Model>{"probe",100,100,true,{std::move(button)}};
    });
    view.frame(0,"disabled"); probe::counters = {}; check(!view.handle("number").send(std::string("bad")) && calls == 0,"Disabled event was type checked/invoked"); copies(0);
    disabled = false; const auto good = encode(view.frame(1,"enabled")); auto current = view.handle("number");
    for (int kind = 0; kind < 2; ++kind) {
        bad_metadata = kind == 0; missing_callback = kind == 1;
        rejects([&] { view.prepare(2,"invalid-metadata"); });
        check(encode(view.record_prepared()) == good,"Rejected metadata replaced snapshot");
    }
    bad_metadata = false; missing_callback = false;
    probe::counters = {}; rejects([&] { (void)current.send(std::int64_t(101)); }); copies(1);
    check(view.model().value == 0 && encode(view.record_prepared()) == good,"Semantic failure was not rolled back");
    probe::counters = {}; check(current.send(std::int64_t(7)),"Failed stage invalidated current handle"); copies(1); view.frame(2,"valid");
    auto before_style = view.handle("number"); const auto frame = encode(view.record_prepared());
    bool style_rejected = false;
    try { styles->reload("invalid style","bad.gstyle"); } catch (const h::StyleError&) { style_rejected = true; }
    check(style_rejected,"Invalid style accepted");
    check(encode(view.record_prepared()) == frame,"Rejected style changed input snapshot");
    probe::counters = {}; check(before_style.send(std::int64_t(8)),"Rejected style invalidated current typed event"); copies(1); view.frame(3,"after-style-failure");
    std::ifstream input(GUI_HYBRID_DEFAULT_STYLE,std::ios::binary); std::string changed((std::istreambuf_iterator<char>(input)),{});
    const auto at = changed.find("margin: 24;"); check(at != std::string::npos,"Missing style anchor"); changed.replace(at,11,"margin: 32;");
    auto stale_style = view.handle("number"); styles->reload(changed,"changed.gstyle");
    probe::counters = {}; check(!stale_style.send(std::string("bad")),"Stale style type checked/invoked"); copies(0);
    // Untyped callbacks keep the original callback-time validation; no event type is guessed.
    h::View<Model> untyped(Model{},styles,[](const auto&,const auto&) {
        return h::Description<Model>{"probe",100,100,true,{h::widget<Model>("plain","button",{0,0,100,32},"Plain",{},true,
            [](Model& model,const pc::Value& value) { model.value = static_cast<int>(h::input_value<std::int64_t>(value)); })}};
    });
    const auto original = encode(untyped.frame(0,"untyped")); check(untyped.typed_input_count() == 0,"Untyped callback acquired guessed metadata");
    probe::counters = {}; rejects([&] { (void)untyped.handle("plain").send(std::string("bad")); }); copies(1);
    check(untyped.model().value == 0 && encode(untyped.record_prepared()) == original,"Untyped failure changed state");
    std::cout << "All four Value types/cross-type pairs, metadata rollback, eligibility order, semantic rollback, untyped fallback, style and owner lifetime passed\n";
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
