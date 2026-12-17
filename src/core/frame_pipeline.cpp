#include <graphics-ui/core/frame_pipeline.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

#if defined(INTERFORYTA_HAS_AXIONTELA)
#include <axiontela/task/JobSystem.hpp>
#endif

namespace graphics_ui::core {

namespace {

bool rectsOverlapOrNear(const LayoutRect& a, const LayoutRect& b, double pad) noexcept {
    return (a.x - pad) <= (b.x + b.width) &&
           (a.x + a.width + pad) >= b.x &&
           (a.y - pad) <= (b.y + b.height) &&
           (a.y + a.height + pad) >= b.y;
}

LayoutRect unionRect(const LayoutRect& a, const LayoutRect& b) noexcept {
    const double x0 = std::min(a.x, b.x);
    const double y0 = std::min(a.y, b.y);
    const double x1 = std::max(a.x + a.width, b.x + b.width);
    const double y1 = std::max(a.y + a.height, b.y + b.height);
    return LayoutRect{x0, y0, std::max(0.0, x1 - x0), std::max(0.0, y1 - y0)};
}

void emitNodeCommands(const UiSnapshotNode& node, std::vector<RenderCommand>& out) {
    if (!node.visible || node.bounds.width <= 0.0 || node.bounds.height <= 0.0) {
        return;
    }
    const bool has_clip = node.clip_rect.has_value();
    if (has_clip) {
        out.push_back(PushClip{*node.clip_rect});
    }
    if (node.fill.alpha > 0) {
        out.push_back(FillRect{node.bounds, node.fill});
    }
    if (node.border_width > 0.0 && node.border_color.alpha > 0) {
        const double bw = std::min({node.border_width, node.bounds.width * 0.5, node.bounds.height * 0.5});
        if (bw > 0.0) {
            out.push_back(FillRect{LayoutRect{node.bounds.x, node.bounds.y, node.bounds.width, bw}, node.border_color});
            out.push_back(FillRect{LayoutRect{node.bounds.x, node.bounds.y + node.bounds.height - bw, node.bounds.width, bw}, node.border_color});
            out.push_back(FillRect{LayoutRect{node.bounds.x, node.bounds.y + bw, bw, std::max(0.0, node.bounds.height - 2.0 * bw)}, node.border_color});
            out.push_back(FillRect{LayoutRect{node.bounds.x + node.bounds.width - bw, node.bounds.y + bw, bw, std::max(0.0, node.bounds.height - 2.0 * bw)}, node.border_color});
        }
    }
    if (!node.text.empty() && node.text_color.alpha > 0) {
        out.push_back(DrawText{node.bounds, node.font_id, node.font_size, node.text, node.text_color});
    }
    if (has_clip) {
        out.push_back(PopClip{});
    }
}

#if !defined(INTERFORYTA_HAS_AXIONTELA)
// Standalone Core용 경량 Persistent Worker 풀 (매 프레임 std::thread 생성 방지).
class PersistentWorkerPool {
public:
    explicit PersistentWorkerPool(std::uint32_t workers) {
        const std::uint32_t clamped = std::min<std::uint32_t>(workers, 64);
        threads_.reserve(clamped);
        for (std::uint32_t i = 0; i < clamped; ++i) {
            threads_.emplace_back([this] { workerLoop(); });
        }
    }

    ~PersistentWorkerPool() {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : threads_) {
            if (t.joinable()) t.join();
        }
    }

    [[nodiscard]] std::uint32_t workerCount() const noexcept {
        return static_cast<std::uint32_t>(threads_.size());
    }

    void runChunks(std::size_t chunk_count, const std::function<void(std::size_t)>& fn) {
        if (threads_.empty() || chunk_count <= 1) {
            for (std::size_t c = 0; c < chunk_count; ++c) fn(c);
            return;
        }
        std::atomic<std::size_t> remaining{chunk_count};
        std::mutex done_mutex;
        std::condition_variable done_cv;

        {
            std::lock_guard lock(mutex_);
            for (std::size_t c = 0; c < chunk_count; ++c) {
                tasks_.push_back([&, c] {
                    fn(c);
                    if (remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                        std::lock_guard dlock(done_mutex);
                        done_cv.notify_one();
                    }
                });
            }
        }
        cv_.notify_all();

        std::unique_lock dlock(done_mutex);
        done_cv.wait(dlock, [&] { return remaining.load(std::memory_order_acquire) == 0; });
    }

private:
    void workerLoop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock lock(mutex_);
                cv_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
                if (stop_ && tasks_.empty()) return;
                task = std::move(tasks_.front());
                tasks_.pop_front();
            }
            task();
        }
    }

    std::vector<std::thread> threads_;
    std::deque<std::function<void()>> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_{false};
};
#endif

} // namespace

// --- DirtyRegionTracker ---

DirtyRegionTracker::DirtyRegionTracker(std::size_t max_rects, double merge_padding) noexcept
    : max_rects_(std::max<std::size_t>(max_rects, 1)), merge_padding_(std::max(merge_padding, 0.0)) {}

void DirtyRegionTracker::reset(double viewport_width, double viewport_height) noexcept {
    viewport_w_ = std::max(0.0, viewport_width);
    viewport_h_ = std::max(0.0, viewport_height);
    full_redraw_ = false;
    reason_ = FullRedrawReason::none;
    rects_.clear();
}

void DirtyRegionTracker::markFullRedraw(FullRedrawReason reason) noexcept {
    full_redraw_ = true;
    reason_ = reason;
    rects_.clear();
    if (viewport_w_ > 0.0 && viewport_h_ > 0.0) {
        rects_.push_back(LayoutRect{0.0, 0.0, viewport_w_, viewport_h_});
    }
}

void DirtyRegionTracker::addDirtyRect(LayoutRect rect) {
    if (full_redraw_) return;
    if (rect.width <= 0.0 || rect.height <= 0.0) return;

    // 뷰포트 경계로 클램프
    if (viewport_w_ > 0.0 && viewport_h_ > 0.0) {
        const double x0 = std::clamp(rect.x, 0.0, viewport_w_);
        const double y0 = std::clamp(rect.y, 0.0, viewport_h_);
        const double x1 = std::clamp(rect.x + rect.width, 0.0, viewport_w_);
        const double y1 = std::clamp(rect.y + rect.height, 0.0, viewport_h_);
        rect = LayoutRect{x0, y0, std::max(0.0, x1 - x0), std::max(0.0, y1 - y0)};
        if (rect.width <= 0.0 || rect.height <= 0.0) return;
    }

    // 겹치거나 근접한 기존 rect와 반복 병합
    bool merged = true;
    while (merged) {
        merged = false;
        for (std::size_t i = 0; i < rects_.size(); ++i) {
            if (rectsOverlapOrNear(rects_[i], rect, merge_padding_)) {
                rect = unionRect(rects_[i], rect);
                rects_.erase(rects_.begin() + static_cast<std::ptrdiff_t>(i));
                merged = true;
                break;
            }
        }
    }

    rects_.push_back(rect);
    if (rects_.size() > max_rects_) {
        markFullRedraw(FullRedrawReason::rect_budget_exceeded);
    }
}

LayoutRect DirtyRegionTracker::boundingRect() const noexcept {
    if (rects_.empty()) return LayoutRect{0.0, 0.0, 0.0, 0.0};
    LayoutRect acc = rects_.front();
    for (std::size_t i = 1; i < rects_.size(); ++i) {
        acc = unionRect(acc, rects_[i]);
    }
    return acc;
}

// --- UiFramePipeline ---

struct UiFramePipeline::Impl {
    std::thread::id owner_thread;
    FramePipelineConfig config;
    std::uint64_t last_revision{0};
#if defined(INTERFORYTA_HAS_AXIONTELA)
    std::unique_ptr<axiontela::JobSystem> job_system;
#else
    std::unique_ptr<PersistentWorkerPool> pool;
#endif

    explicit Impl(FramePipelineConfig cfg)
        : owner_thread(std::this_thread::get_id()), config(cfg) {
        if (config.chunk_size == 0) config.chunk_size = 128;
#if defined(INTERFORYTA_HAS_AXIONTELA)
        if (config.worker_count > 0) {
            job_system = std::make_unique<axiontela::JobSystem>(config.worker_count, axiontela::ExecutionMode::Parallel);
        }
#else
        if (config.worker_count > 0) {
            pool = std::make_unique<PersistentWorkerPool>(config.worker_count);
        }
#endif
    }
};

Result<std::unique_ptr<UiFramePipeline>> UiFramePipeline::create(FramePipelineConfig config) {
    auto impl = std::make_unique<Impl>(config);
    return std::unique_ptr<UiFramePipeline>(new UiFramePipeline(std::move(impl)));
}

UiFramePipeline::UiFramePipeline(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
UiFramePipeline::~UiFramePipeline() noexcept = default;

Result<PreparedFrameResult> UiFramePipeline::prepareFrame(const UiFrameSnapshot& snapshot) {
    if (std::this_thread::get_id() != impl_->owner_thread) {
        return std::unexpected(ErrorCode::wrong_thread);
    }
    if (snapshot.frame_revision == 0 || snapshot.frame_revision <= impl_->last_revision) {
        return std::unexpected(ErrorCode::invalid_argument);
    }

    const auto t_start = std::chrono::steady_clock::now();
    const std::size_t n = snapshot.nodes.size();
    const bool use_parallel =
        (impl_->config.worker_count > 0) &&
        (n >= impl_->config.parallel_threshold);

    PreparedFrameResult out;
    out.frame_revision = snapshot.frame_revision;

    if (!use_parallel) {
        out.commands.reserve(n * 2);
        for (const auto& node : snapshot.nodes) {
            emitNodeCommands(node, out.commands);
        }
        const auto t_end = std::chrono::steady_clock::now();
        impl_->last_revision = snapshot.frame_revision;
        out.timings = FramePipelineTimings{
            std::chrono::duration<double, std::micro>(t_end - t_start).count(),
            0.0,
            std::chrono::duration<double, std::micro>(t_end - t_start).count(),
            impl_->config.worker_count,
            false,
            usingAxiontela(),
            n,
            out.commands.size(),
        };
        return out;
    }

    const std::size_t chunk_sz = impl_->config.chunk_size;
    const std::size_t num_chunks = (n + chunk_sz - 1) / chunk_sz;
    std::vector<std::vector<RenderCommand>> chunk_outputs(num_chunks);

    auto run_chunk = [&](std::size_t chunk_idx) {
        const std::size_t begin = chunk_idx * chunk_sz;
        const std::size_t end = std::min(begin + chunk_sz, n);
        auto& dst = chunk_outputs[chunk_idx];
        dst.reserve((end - begin) * 2);
        for (std::size_t i = begin; i < end; ++i) {
            emitNodeCommands(snapshot.nodes[i], dst);
        }
    };

#if defined(INTERFORYTA_HAS_AXIONTELA)
    axiontela::JobGroup group;
    for (std::size_t c = 0; c < num_chunks; ++c) {
        impl_->job_system->submit(group, [&, c] { run_chunk(c); }, axiontela::TaskPriority::High);
    }
    group.wait();
#else
    impl_->pool->runChunks(num_chunks, run_chunk);
#endif

    const auto t_mid = std::chrono::steady_clock::now();

    // 결정적(deterministic) 순서로 병합: chunk 0 .. num_chunks-1 순서를 엄격히 유지한다.
    std::size_t total_cmds = 0;
    for (const auto& c : chunk_outputs) total_cmds += c.size();
    out.commands.reserve(total_cmds);
    for (auto& c : chunk_outputs) {
        for (auto& cmd : c) {
            out.commands.push_back(std::move(cmd));
        }
    }

    const auto t_end = std::chrono::steady_clock::now();
    impl_->last_revision = snapshot.frame_revision;
    out.timings = FramePipelineTimings{
        std::chrono::duration<double, std::micro>(t_mid - t_start).count(),
        std::chrono::duration<double, std::micro>(t_end - t_mid).count(),
        std::chrono::duration<double, std::micro>(t_end - t_start).count(),
        workerCount(),
        true,
        usingAxiontela(),
        n,
        out.commands.size(),
    };
    return out;
}

std::uint32_t UiFramePipeline::workerCount() const noexcept {
#if defined(INTERFORYTA_HAS_AXIONTELA)
    return impl_->job_system ? impl_->job_system->workerCount() : 0;
#else
    return impl_->pool ? impl_->pool->workerCount() : 0;
#endif
}

std::uint64_t UiFramePipeline::lastCompletedRevision() const noexcept {
    return impl_->last_revision;
}

bool UiFramePipeline::usingAxiontela() const noexcept {
#if defined(INTERFORYTA_HAS_AXIONTELA)
    return true;
#else
    return false;
#endif
}

} // namespace graphics_ui::core
