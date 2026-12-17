#include <graphics-ui/core/charts.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <iomanip>

namespace graphics_ui::core {
namespace {

std::string formatTick(double value) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision((std::fabs(value - std::round(value)) < 1e-6) ? 0 : 1) << value;
    return oss.str();
}

} // namespace

Result<ChartLayout> buildChartLayout(const ChartSpec& spec, LayoutRect bounds) {
    if (!std::isfinite(bounds.x) || !std::isfinite(bounds.y) ||
        !std::isfinite(bounds.width) || !std::isfinite(bounds.height) ||
        bounds.width < 40.0 || bounds.height < 40.0) {
        return std::unexpected(ErrorCode::invalid_argument);
    }
    if (spec.series.empty()) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    double min_v = std::numeric_limits<double>::infinity();
    double max_v = -std::numeric_limits<double>::infinity();
    std::size_t max_points = 0;

    for (const auto& s : spec.series) {
        if (s.points.empty()) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        max_points = std::max(max_points, s.points.size());
        for (const auto& p : s.points) {
            if (!std::isfinite(p.value)) {
                return std::unexpected(ErrorCode::invalid_argument);
            }
            if (spec.kind == ChartKind::pie && p.value < 0.0) {
                return std::unexpected(ErrorCode::invalid_argument);
            }
            min_v = std::min(min_v, p.value);
            max_v = std::max(max_v, p.value);
        }
    }

    ChartLayout out{};
    out.bounds = bounds;
    out.draws.push_back(FillRect{bounds, spec.background_color});

    const double title_h = spec.title.empty() ? 8.0 : (spec.em_size * 2.1);
    if (!spec.title.empty()) {
        out.draws.push_back(DrawText{
            LayoutRect{bounds.x + 12.0, bounds.y + 8.0, bounds.width - 24.0, title_h},
            spec.font,
            spec.em_size * 1.15,
            spec.title,
            spec.label_color,
        });
    }

    const double pad_left = (spec.kind == ChartKind::pie) ? 16.0 : 52.0;
    const double pad_right = 16.0;
    const double pad_top = spec.title.empty() ? 12.0 : (title_h + 14.0);
    const double pad_bottom = (spec.kind == ChartKind::pie) ? 16.0 : 24.0;
    const LayoutRect plot{
        bounds.x + pad_left,
        bounds.y + pad_top,
        std::max(10.0, bounds.width - pad_left - pad_right),
        std::max(10.0, bounds.height - pad_top - pad_bottom),
    };
    out.plot_bounds = plot;

    if (spec.kind == ChartKind::pie) {
        const auto& s = spec.series[0];
        double total = 0.0;
        for (const auto& p : s.points) total += p.value;
        if (total <= 0.0) {
            return std::unexpected(ErrorCode::invalid_argument);
        }
        out.min_value = 0.0;
        out.max_value = total;
        // 수평 분할 누적 막대/파이 레전드 표현으로 GPU/Core 호환 사각형 기반 시각화를 제공한다.
        double cur_x = plot.x;
        const double bar_h = std::min(48.0, plot.height * 0.45);
        const double bar_y = plot.y + (plot.height - bar_h) * 0.5;
        for (std::size_t pi = 0; pi < s.points.size(); ++pi) {
            const double frac = s.points[pi].value / total;
            const double seg_w = std::max(2.0, plot.width * frac);
            const RenderColor seg_color{
                static_cast<std::uint8_t>((static_cast<unsigned>(s.color.red) + pi * 53u) % 256u),
                static_cast<std::uint8_t>((static_cast<unsigned>(s.color.green) + pi * 97u) % 256u),
                static_cast<std::uint8_t>((static_cast<unsigned>(s.color.blue) + pi * 37u) % 256u),
                255u,
            };
            const LayoutRect rect{cur_x, bar_y, seg_w, bar_h};
            out.draws.push_back(FillRect{rect, seg_color});
            out.hit_entries.push_back(ChartHitEntry{
                0, pi, s.name, s.points[pi].label, s.points[pi].value, frac * 100.0, rect});
            cur_x += seg_w;
        }
        return std::move(out);
    }

    // 축 범위 정규화 (bar/area는 0 기준선 포함).
    if (spec.kind == ChartKind::bar || spec.kind == ChartKind::area) {
        min_v = std::min(0.0, min_v);
    }
    if (std::fabs(max_v - min_v) < 1e-9) {
        max_v = min_v + 1.0;
    }
    out.min_value = min_v;
    out.max_value = max_v;

    const std::uint32_t ticks = std::max<std::uint32_t>(2u, spec.y_tick_count);
    for (std::uint32_t t = 0; t <= ticks; ++t) {
        const double ratio = static_cast<double>(t) / static_cast<double>(ticks);
        const double val = min_v + (max_v - min_v) * ratio;
        out.y_ticks.push_back(val);
        const double y = plot.y + plot.height - ratio * plot.height;
        out.draws.push_back(FillRect{LayoutRect{plot.x, y, plot.width, 1.0}, spec.grid_color});
        out.draws.push_back(DrawText{
            LayoutRect{bounds.x + 4.0, y - spec.em_size * 0.6, pad_left - 8.0, spec.em_size * 1.2},
            spec.font,
            spec.em_size * 0.85,
            formatTick(val),
            spec.label_color,
        });
    }

    auto valueToY = [&](double v) noexcept {
        const double norm = (v - min_v) / (max_v - min_v);
        return plot.y + plot.height - norm * plot.height;
    };

    const double slot_w = plot.width / static_cast<double>(max_points);
    const std::size_t series_count = spec.series.size();

    auto drawLineSegment = [&](double x0, double y0, double x1, double y1, RenderColor color, double thickness) {
        const double dx = x1 - x0;
        const double dy = y1 - y0;
        const double dist = std::hypot(dx, dy);
        if (dist < 0.5) {
            out.draws.push_back(FillRect{
                LayoutRect{x0 - thickness * 0.5, y0 - thickness * 0.5, thickness, thickness}, color});
            return;
        }
        const int steps = std::clamp(static_cast<int>(std::ceil(dist / 2.0)), 1, 96);
        const double seg_len = std::max(thickness, dist / static_cast<double>(steps) + 0.8);
        for (int k = 0; k <= steps; ++k) {
            const double t = static_cast<double>(k) / static_cast<double>(steps);
            const double px = x0 + dx * t;
            const double py = y0 + dy * t;
            const double w = (std::fabs(dx) >= std::fabs(dy)) ? seg_len : thickness;
            const double h = (std::fabs(dy) > std::fabs(dx)) ? seg_len : thickness;
            out.draws.push_back(FillRect{LayoutRect{px - w * 0.5, py - h * 0.5, w, h}, color});
        }
    };

    for (std::size_t si = 0; si < series_count; ++si) {
        const auto& s = spec.series[si];
        if (spec.kind == ChartKind::bar) {
            for (std::size_t pi = 0; pi < s.points.size(); ++pi) {
                const auto& pt = s.points[pi];
                const double py = valueToY(pt.value);
                const double group_pad = slot_w * 0.14;
                const double bar_w = std::max(2.0, (slot_w - group_pad * 2.0) / static_cast<double>(series_count));
                const double bx = plot.x + static_cast<double>(pi) * slot_w + group_pad + static_cast<double>(si) * bar_w;
                const double zero_y = valueToY(0.0);
                const double top_y = std::min(py, zero_y);
                const double h = std::max(2.0, std::fabs(zero_y - py));
                const LayoutRect rect{bx, top_y, bar_w - 1.0, h};
                out.draws.push_back(FillRect{rect, s.color});
                out.hit_entries.push_back(ChartHitEntry{si, pi, s.name, pt.label, pt.value, 0.0, rect});
            }
            continue;
        }

        // Line / Area 차트: 연속 보간 영역 채움 + 꺾은선 연결 + 데이터 포인트 마커.
        const std::size_t n = s.points.size();
        auto pointX = [&](std::size_t idx) noexcept {
            if (n <= 1u) return plot.x + plot.width * 0.5;
            return plot.x + (plot.width * static_cast<double>(idx)) / static_cast<double>(n - 1u);
        };

        const double zero_y = std::clamp(valueToY(0.0), plot.y, plot.y + plot.height);

        // 1) Area 반투명 연속 채움 (인접 두 점 사이를 3px 컬럼 슬라이스로 선형 보간).
        if (spec.kind == ChartKind::area && n >= 2u) {
            RenderColor fill_c = s.color;
            fill_c.alpha = 68u;
            for (std::size_t pi = 0; pi + 1u < n; ++pi) {
                const double x0 = pointX(pi);
                const double y0 = valueToY(s.points[pi].value);
                const double x1 = pointX(pi + 1u);
                const double y1 = valueToY(s.points[pi + 1u].value);
                const double span_x = std::max(1.0, x1 - x0);
                const int cols = std::clamp(static_cast<int>(std::ceil(span_x / 3.0)), 1, 64);
                const double col_w = span_x / static_cast<double>(cols);
                for (int c = 0; c < cols; ++c) {
                    const double t = (static_cast<double>(c) + 0.5) / static_cast<double>(cols);
                    const double cy = y0 + (y1 - y0) * t;
                    const double top_y = std::min(cy, zero_y);
                    const double h = std::max(1.0, std::fabs(zero_y - cy));
                    out.draws.push_back(FillRect{
                        LayoutRect{x0 + static_cast<double>(c) * col_w, top_y, col_w + 0.6, h}, fill_c});
                }
            }
        }

        // 2) 연속 꺾은선 연결 (Line & Area 공통).
        for (std::size_t pi = 0; pi + 1u < n; ++pi) {
            const double x0 = pointX(pi);
            const double y0 = valueToY(s.points[pi].value);
            const double x1 = pointX(pi + 1u);
            const double y1 = valueToY(s.points[pi + 1u].value);
            drawLineSegment(x0, y0, x1, y1, s.color, 2.2);
        }

        // 3) 포인트 마커 및 호버 히트 영역.
        for (std::size_t pi = 0; pi < n; ++pi) {
            const auto& pt = s.points[pi];
            const double cx = pointX(pi);
            const double cy = valueToY(pt.value);
            if (n <= 32u || pi == 0u || pi + 1u == n) {
                out.draws.push_back(FillRect{LayoutRect{cx - 2.5, cy - 2.5, 5.0, 5.0}, s.color});
            }
            const LayoutRect hit_rect{cx - 6.0, cy - 6.0, 12.0, 12.0};
            out.hit_entries.push_back(ChartHitEntry{si, pi, s.name, pt.label, pt.value, 0.0, hit_rect});
        }
    }

    return std::move(out);
}

std::optional<ChartHitEntry> hitTestChart(const ChartLayout& layout, LayoutPoint point) noexcept {
    for (auto it = layout.hit_entries.rbegin(); it != layout.hit_entries.rend(); ++it) {
        const auto& r = it->hit_bounds;
        if (point.x >= r.x && point.x <= r.x + r.width &&
            point.y >= r.y && point.y <= r.y + r.height) {
            return *it;
        }
    }
    return std::nullopt;
}

std::vector<ChartPoint> downsampleChartPoints(
    const std::vector<ChartPoint>& points,
    std::size_t max_points) {
    if (max_points == 0) {
        return {};
    }
    if (points.size() <= max_points || max_points < 4) {
        if (points.size() <= max_points) {
            return points;
        }
        std::vector<ChartPoint> small;
        small.reserve(max_points);
        for (std::size_t i = 0; i < max_points; ++i) {
            const std::size_t idx = (i * (points.size() - 1)) / std::max<std::size_t>(max_points - 1, 1);
            small.push_back(points[idx]);
        }
        return small;
    }

    // Min-Max bucket downsampling: 각 버킷에서 최소·최대 포인트를 원래 시간 순으로 보존한다.
    const std::size_t buckets = max_points / 2;
    std::vector<ChartPoint> out;
    out.reserve(buckets * 2);

    const double bucket_width = static_cast<double>(points.size()) / static_cast<double>(buckets);
    for (std::size_t b = 0; b < buckets; ++b) {
        const std::size_t start = static_cast<std::size_t>(static_cast<double>(b) * bucket_width);
        const std::size_t end = (b + 1 == buckets)
            ? points.size()
            : std::min(points.size(), static_cast<std::size_t>(static_cast<double>(b + 1) * bucket_width));
        if (start >= end) continue;

        std::size_t min_idx = start;
        std::size_t max_idx = start;
        for (std::size_t i = start + 1; i < end; ++i) {
            if (points[i].value < points[min_idx].value) min_idx = i;
            if (points[i].value > points[max_idx].value) max_idx = i;
        }
        if (min_idx == max_idx) {
            out.push_back(points[min_idx]);
        } else if (min_idx < max_idx) {
            out.push_back(points[min_idx]);
            out.push_back(points[max_idx]);
        } else {
            out.push_back(points[max_idx]);
            out.push_back(points[min_idx]);
        }
    }
    return out;
}

} // namespace graphics_ui::core
