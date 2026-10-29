#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

// Domain workload and expected geometry only; this is not a UI/layout engine or a timer.
namespace graphics_ui::research {
struct ComponentGridSpec {
    int breakpoint, wide_columns, narrow_columns, padding, gap, cell_height;
    std::size_t max_units;
};
struct ComponentProbe {
    std::size_t id;
    std::uint64_t version;
    std::string label;
    double x, y, width, height;
};
class ComponentWorkload {
    struct Unit { std::uint64_t version=0; std::string label; };
    ComponentGridSpec spec_;
    std::vector<Unit> units_;
    int width_, columns_;
    std::uint64_t last_version_=0;
    void require_live() const {
        if(units_.empty())throw std::logic_error("R4 workload is destroyed");
    }
public:
    ComponentWorkload(std::size_t count, int width, ComponentGridSpec spec):spec_(spec),width_(0),columns_(0) {
        if(!count||count>spec.max_units||spec.breakpoint<=0||spec.wide_columns<=0||spec.narrow_columns<=0
            ||spec.padding<0||spec.gap<0||spec.cell_height<=0)throw std::invalid_argument("Invalid R4 grid/count");
        units_.reserve(count);
        for(std::size_t i=0;i<count;++i)units_.push_back(Unit{0,"Item "+std::to_string(i)});
        resize(width);
    }
    void resize(int width) {
        require_live();
        const int columns=width>=spec_.breakpoint?spec_.wide_columns:spec_.narrow_columns;
        const double available=double(width)-2.0*spec_.padding-double(columns-1)*spec_.gap;
        if(width<=0||available<=0)throw std::invalid_argument("R4 grid has no positive cell width");
        width_=width;columns_=columns;
    }
    void update(std::size_t index, std::uint64_t version) {
        require_live();
        if(index>=units_.size())throw std::out_of_range("R4 target index");
        if(!version||version<=last_version_)throw std::invalid_argument("R4 version must advance");
        units_[index]=Unit{version,"Updated Item "+std::to_string(index)+" #"+std::to_string(version)};
        last_version_=version;
    }
    [[nodiscard]] ComponentProbe probe(std::size_t index) const {
        require_live();
        if(index>=units_.size())throw std::out_of_range("R4 probe index");
        const double cell=(double(width_)-2.0*spec_.padding-double(columns_-1)*spec_.gap)/columns_;
        const auto& unit=units_[index];
        return ComponentProbe{index,unit.version,unit.label,
            spec_.padding+double(index%columns_)*(cell+spec_.gap),
            spec_.padding+double(index/columns_)*(double(spec_.cell_height)+spec_.gap),cell,double(spec_.cell_height)};
    }
    [[nodiscard]] double content_height() const {
        if(units_.empty())return 0;
        const std::size_t rows=1+(units_.size()-1)/static_cast<std::size_t>(columns_);
        return 2.0*spec_.padding+double(rows)*spec_.cell_height+double(rows-1)*spec_.gap;
    }
    [[nodiscard]] std::size_t size() const {return units_.size();}
    [[nodiscard]] int columns() const {return units_.empty()?0:columns_;}
    void destroy() {units_.clear();} // Domain element destruction; does not claim allocator/OS memory release.
};
}
