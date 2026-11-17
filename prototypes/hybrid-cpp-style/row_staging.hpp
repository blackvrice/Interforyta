#pragma once
#include "dynamic_list.hpp"
#if !defined(GUI_ROW_STAGING_STUDY) || !defined(GUI_HYBRID_INPUT_STUDY) || !defined(GUI_HYBRID_PREFLIGHT_INPUT)
#error "Row staging study requires explicit study and preflight input targets"
#endif

// Research-only row payload ownership alternatives. Ordinary DynamicList remains unchanged.
namespace graphics_ui::hybrid::row_study {
struct Counts {
    std::uint64_t model_copies{}, root_refs_copied{}, table_copies{}, pointer_slots_copied{}, row_copies{}, row_fields_copied{};
};
#ifdef GUI_ROW_STAGING_COUNTS
inline thread_local Counts counts;
inline void model_copy(bool shared) { ++counts.model_copies; counts.root_refs_copied += shared; }
inline void table_copy(std::size_t size) { ++counts.table_copies; counts.pointer_slots_copied += size; }
inline void row_copy() { ++counts.row_copies; counts.row_fields_copied += 3; }
#else
inline void model_copy(bool) {}
inline void table_copy(std::size_t) {}
inline void row_copy() {}
#endif
struct Row {
    dynamic_input::Card card;
    explicit Row(dynamic_input::Card value) : card(std::move(value)) {}
    Row(const Row& other) : card(other.card) { row_copy(); }
    Row(Row&&) noexcept = default;
    Row& operator=(const Row&) = delete;
    Row& operator=(Row&&) noexcept = default;
};
template<class Model> void validate_rows(const Model& model) {
    if (model.size() > 2047) throw std::invalid_argument("Row study limit");
    std::set<std::string> ids;
    for (std::size_t index = 0; index < model.size(); ++index) {
        const auto& card = model.card(index);
        if (card.id.empty() || card.id.size() > 256 || card.value < 0 || !ids.insert(card.id).second)
            throw std::invalid_argument("Invalid staged row");
        (void)research::utf8_length(card.id); (void)research::utf8_length(card.title);
    }
}
template<class Model> std::size_t find_row(const Model& model, const std::string& key) {
    for (std::size_t index = 0; index < model.size(); ++index) if (model.card(index).id == key) return index;
    throw std::invalid_argument("Missing staged row ID");
}
inline void increment_row(dynamic_input::Card& card) {
    if (card.value == std::numeric_limits<int>::max()) throw std::overflow_error("Staged row increment overflow");
    ++card.value;
}
class WholeModel {
    std::vector<Row> rows_;
public:
    explicit WholeModel(std::vector<dynamic_input::Card> input) {
        rows_.reserve(input.size()); for (auto& card : input) rows_.emplace_back(std::move(card));
    }
    WholeModel(const WholeModel& other) : rows_(other.rows_) { model_copy(false); }
    WholeModel(WholeModel&&) noexcept = default;
    WholeModel& operator=(WholeModel&&) noexcept = default;
    std::size_t size() const { return rows_.size(); }
    const dynamic_input::Card& card(std::size_t index) const { return rows_.at(index).card; }
    void validate() const { validate_rows(*this); }
    void increment(const std::string& key) { increment_row(rows_.at(find_row(*this,key)).card); }
    void invalid_title(const std::string& key) { rows_.at(find_row(*this,key)).card.title = std::string(1,static_cast<char>(0xff)); }
};
class SharedModel {
public:
    using Table = std::vector<std::shared_ptr<const Row>>;
private:
    std::shared_ptr<const Table> rows_;
    const Table& rows() const { if (!rows_) throw std::logic_error("Moved-from shared row model"); return *rows_; }
    template<class Edit> void edit(const std::string& key, Edit operation) {
        const auto index = find_row(*this,key);
        auto table = std::make_shared<Table>(rows()); table_copy(table->size());
        auto row = std::make_shared<Row>(*table->at(index));
        operation(row->card); table->at(index) = std::move(row); rows_ = std::move(table);
    }
public:
    explicit SharedModel(std::vector<dynamic_input::Card> input) {
        auto table = std::make_shared<Table>(); table->reserve(input.size());
        for (auto& card : input) table->push_back(std::make_shared<const Row>(std::move(card)));
        rows_ = std::move(table);
    }
    SharedModel(const SharedModel& other) : rows_(other.rows_) { model_copy(true); }
    SharedModel(SharedModel&&) noexcept = default;
    SharedModel& operator=(SharedModel&&) noexcept = default;
    std::size_t size() const { return rows().size(); }
    const dynamic_input::Card& card(std::size_t index) const { return rows().at(index)->card; }
    auto root_snapshot() const { (void)rows(); return rows_; }
    void validate() const { validate_rows(*this); }
    void increment(const std::string& key) { edit(key,increment_row); }
    void invalid_title(const std::string& key) { edit(key,[](auto& card) { card.title = std::string(1,static_cast<char>(0xff)); }); }
};
template<class Model> Description<Model> description(const Model& model, const Sheet& style) {
    Description<Model> result{"dashboard",1440,900,true,{}}; auto& out = result.widgets;
    out.push_back(widget<Model>("dynamic.root","canvas",{0,0,1440,900}));
    out.push_back(widget<Model>("dynamic.title","label",{style.metric("margin"),style.metric("margin"),style.metric("dynamic_title_width"),style.metric("line_height")},"Dynamic cards"));
    for (std::size_t index = 0; index < model.size(); ++index) {
        const auto& card = model.card(index); const int y = style.metric("dynamic_row_y") + static_cast<int>(index) * style.metric("dynamic_row_pitch");
        out.push_back(widget<Model>("dynamic.card."+card.id,"metric",{style.metric("margin"),y,style.metric("dynamic_row_width"),style.metric("dynamic_row_height")},
            card.title+": "+std::to_string(card.value),std::int64_t(card.value)));
        out.push_back(typed_input<std::monostate>(widget<Model>("dynamic.increment."+card.id,"button",{style.metric("dynamic_button_x"),y,style.metric("dynamic_button_width"),style.metric("line_height")},
            "Increment",{},true,[key=card.id](Model& target,const pc::Value& value) { (void)input_value<std::monostate>(value); target.increment(key); })));
    }
    return result;
}
template<class Model> class List {
    std::shared_ptr<Styles> styles_;
public:
    View<Model> view;
    explicit List(std::vector<dynamic_input::Card> cards) : styles_(std::make_shared<Styles>(GUI_HYBRID_DYNAMIC_STYLE,validate_dynamic_style)),
        view(Model(std::move(cards)),styles_,description<Model>) {}
    std::vector<dynamic_input::Card> cards() const {
        std::vector<dynamic_input::Card> result;
        for (std::size_t index=0; index<view.model().size(); ++index) result.push_back(view.model().card(index)); return result;
    }
    auto handle(std::string id) { return view.handle(std::move(id)); }
    pc::Frame frame(int sequence,std::string event) { return view.frame(sequence,std::move(event)); }
    Styles& style() const { if (!styles_) throw std::logic_error("Moved-from row study list"); return *styles_; }
    void invalid_increment() { view.mutate([](auto& model) { model.increment("absent"); }); }
    void partial_write() { view.mutate([](auto& model) { model.increment(model.card(model.size()-1).id); throw std::runtime_error("Probe partial-write rejection"); }); }
};
}
