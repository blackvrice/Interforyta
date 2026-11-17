#pragma once
#include "row_staging.hpp"
#ifndef GUI_ROW_HISTORY_STUDY
#error "History retention requires an explicit study target"
#endif

namespace graphics_ui::hybrid::row_study {
// Research-only FIFO. Capturing may temporarily use limit+1 slots; eviction is
// explicit so the two operations can be timed separately. Readers are const.
template<class Model> class History {
    static_assert(std::is_nothrow_move_constructible_v<Model> && std::is_nothrow_move_assignable_v<Model>,
                  "FIFO eviction requires nonthrowing model moves");
public:
    struct Entry {
        int step;
        Model model;
        Entry(int sequence,const Model& source) : step(sequence),model(source) {}
    };
private:
    std::size_t limit_;
    std::vector<Entry> entries_;
public:
    explicit History(std::size_t limit) : limit_(limit) { if(limit) entries_.reserve(limit+1); }
    void capture(int step,const Model& model) {
        if(!limit_ || entries_.size()>limit_) throw std::logic_error("History capture without eviction/capacity");
        entries_.emplace_back(step,model);
    }
    bool needs_eviction() const { return entries_.size()>limit_; }
    void evict() {
        if(!needs_eviction()) throw std::logic_error("History eviction without overflow");
        entries_.erase(entries_.begin());
    }
    const auto& entries() const { return entries_; }
    std::size_t size() const { return entries_.size(); }
    std::size_t capacity() const { return entries_.capacity(); }
    void release() { std::vector<Entry>{}.swap(entries_); }
};
}
