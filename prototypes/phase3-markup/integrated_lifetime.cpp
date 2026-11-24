#include "selected_api_editor.hpp"
#include "../lifecycle-study/lifecycle.hpp"

#include <array>
#include <condition_variable>
#include <iostream>
#include <span>

namespace {
namespace life = graphics_ui::lifecycle_study;
namespace dsl = selected_api::dsl;
namespace pc = dsl::pc;

enum class Control { select, dock, resize, viewport };
enum class Dispatch { applied, deferred, rejected };

constexpr std::array nodes{
    std::pair{"editor.root", "canvas"}, std::pair{"editor.explorer", "label"},
    std::pair{"editor.select-camera", "button"}, std::pair{"editor.dock", "button"},
    std::pair{"editor.splitter", "button"}, std::pair{"editor.viewport-toggle", "button"},
    std::pair{"editor.viewport", "label"}, std::pair{"editor.scene.selection", "label"},
    std::pair{"editor.preview.selection", "label"},
};
const life::Path viewport_path{{life::Kind::root, 0}, {life::Kind::text, 6}};

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

auto find_node(const pc::Frame& frame, std::string_view id) {
    return std::find_if(frame.nodes.begin(), frame.nodes.end(), [=](const auto& item) { return item.id == id; });
}

life::Tree declaration(const pc::Frame& frame) {
    check(!frame.nodes.empty() && frame.nodes.front().id == nodes.front().first &&
          frame.nodes.front().role == nodes.front().second, "The selected Editor requires a canvas root");
    life::Decl root{{life::Kind::root, 0}, 0, frame.nodes.front().bounds.width, true, true, {}};
    for (const auto& widget : std::span(frame.nodes).subspan(1)) {
        const auto found = std::find_if(nodes.begin() + 1, nodes.end(),
            [&](const auto& item) { return widget.id == item.first && widget.role == item.second; });
        check(found != nodes.end(), "Unregistered Editor lifecycle identity");
        const auto kind = widget.role == "button" ? life::Kind::card : life::Kind::text;
        const auto key = static_cast<int>(found - nodes.begin());
        root.children.push_back(life::node({{kind, key}, 0, widget.bounds.width, true, true, {}}));
    }
    return life::node(std::move(root));
}

dsl::Program invalid_layout(dsl::Program document) {
    for (auto& statement : document.statements) {
        if (statement.kind != dsl::Statement::Kind::conditional) continue;
        for (auto& child : statement.children) {
            if (child.expression.value != pc::Value{std::string("editor.viewport")}) continue;
            auto& width = child.properties.at("layout").args.at(2);
            width = {dsl::Expr::Kind::literal, width.at, {}, std::int64_t{0}, {}};
            return document;
        }
    }
    throw std::logic_error("Missing Viewport layout for rejection control");
}

class Preview {
    struct Published {
        dsl::Session session;
        pc::Frame frame;
    };

    const dsl::Program document_;
    life::Owner owner_{life::Mode::retained};
    std::unique_ptr<Published> live_;
    std::optional<Control> deferred_;
    bool dispatching_{};
    bool closed_{};

    void publish(dsl::Session candidate, const char* event, bool fail) {
        auto frame = candidate.frame(live_ ? live_->frame.sequence + 1 : 0, event);
        auto stage = owner_.prepare(declaration(frame));
        auto next = std::make_unique<Published>(Published{std::move(candidate), std::move(frame)});
        owner_.commit(stage, fail, [&]() noexcept {
            live_.swap(next);
            next.reset(); // Invalidate frame-specific input before synchronous stop callbacks run.
        });
    }

    void apply(Control control, const char* event, bool fail) {
        constexpr std::array keys{"editor.select-camera", "editor.dock", "editor.splitter", "editor.viewport-toggle"};
        dsl::Session candidate(document_, live_->session.environment(), selected_api::dock_actions());
        candidate.prepare(live_->frame.sequence, "command_source");
        check(candidate.handle(keys.at(static_cast<std::size_t>(control))).send(), "Selected command rejected");
        publish(std::move(candidate), event, fail);
    }

public:
    explicit Preview(dsl::Program document) : document_(std::move(document)) {
        publish(dsl::Session(document_, selected_api::editor_environment(), selected_api::dock_actions()), "initial", false);
    }

    bool active() const { return static_cast<bool>(live_); }
    const pc::Frame& frame() const { return live_->frame; }
    dsl::Session::Handle handle(const char* id) const { return live_->session.handle(id); }
    life::Owner& owner() { return owner_; }

    Dispatch send(Control control, const char* event, bool fail = false) {
        if (closed_) return Dispatch::rejected;
        if (dispatching_) {
            if (deferred_) return Dispatch::rejected;
            deferred_ = control;
            return Dispatch::deferred;
        }
        dispatching_ = true;
        try {
            apply(control, event, fail);
            while (const auto pending = std::exchange(deferred_, std::nullopt))
                apply(*pending, "deferred_dock", false);
        } catch (...) {
            deferred_.reset();
            dispatching_ = false;
            throw;
        }
        dispatching_ = false;
        return Dispatch::applied;
    }

    void publish_invalid_document() {
        publish(dsl::Session(invalid_layout(document_), live_->session.environment(), selected_api::dock_actions()),
                "invalid", false);
    }

    std::size_t close() {
        closed_ = true;
        live_.reset();
        return owner_.close();
    }
};

struct Checkpoint {
    pc::Frame frame;
    life::Frame lifecycle;
};

Checkpoint capture(Preview& preview) {
    auto lifecycle = preview.owner().frame();
    const auto& frame = preview.frame();
    check(lifecycle.revision == static_cast<std::uint64_t>(frame.sequence) + 1 &&
          lifecycle.cells.size() == frame.nodes.size() && lifecycle.subscriptions == frame.nodes.size(),
          "Published frame and lifecycle state differ");
    return {frame, std::move(lifecycle)};
}

void post_from_worker(const life::Owner::Sender& sender, const life::Owner::Ticket& ticket, int delta) {
    bool accepted = false;
    {
        std::jthread worker([&] { accepted = sender.post(ticket, delta); });
    }
    check(accepted, "Worker completion was not queued");
}

std::string_view outcome(life::Owner::Outcome result) {
    switch (result) {
    case life::Owner::Outcome::applied: return "applied";
    case life::Owner::Outcome::stale: return "stale";
    case life::Owner::Outcome::invalid: return "invalid";
    }
    throw std::logic_error("Unknown worker completion outcome");
}

std::size_t shutdown(Preview& preview, const life::Owner::Sender& sender, const life::Owner::Ticket& ticket) {
    post_from_worker(sender, ticket, 1);
    bool post_after_close = true, closed_before_cancel = false;
    const std::stop_callback cancelled(ticket.stop_token(), [&] {
        closed_before_cancel = !preview.active() && preview.send(Control::dock, "closed") == Dispatch::rejected;
    });
    std::mutex mutex;
    std::condition_variable_any wake;
    bool closed = false;
    std::jthread worker([&](std::stop_token stop) {
        std::unique_lock lock(mutex);
        if (!wake.wait(lock, stop, [&] { return closed; })) return;
        lock.unlock();
        post_after_close = sender.post(ticket, 1);
    });
    const auto dropped = preview.close();
    {
        const std::scoped_lock lock(mutex);
        closed = true;
    }
    wake.notify_one();
    worker.join();
    check(dropped == 1 && closed_before_cancel && !post_after_close && ticket.stop_token().stop_requested(),
          "Shutdown accepted a late completion or published a callback update");
    return dropped;
}

void verify(dsl::Program document) {
    std::vector<Checkpoint> checkpoints;
    std::vector<std::string_view> completions;
    std::size_t dropped{};
    std::string rejected_document;
    std::optional<life::Owner::Sender> retired_sender;
    std::optional<life::Owner::Ticket> shutdown_ticket;
    std::optional<dsl::Session::Handle> retired_command;
    std::uint64_t old_generation{}, restored_generation{};
    {
        Preview preview(std::move(document));
        auto& owner = preview.owner();
        const auto sender = owner.sender();
        retired_sender = sender;
        checkpoints.push_back(capture(preview));
        const auto first_input = preview.handle("editor.select-camera");
        check(preview.send(Control::select, "select_camera") == Dispatch::applied && !first_input.send(),
              "Previous frame accepted a command after selection");
        checkpoints.push_back(capture(preview));
        const auto old = owner.lease(viewport_path);
        old_generation = old.generation();
        const auto ready = owner.start(old, 0).value();
        const auto queued = owner.start(old, 1).value();
        const auto late = owner.start(old, 2).value();

        post_from_worker(sender, ready, 1);
        owner.drain([&](const auto result) {
            completions.push_back(outcome(result));
            if (result == life::Owner::Outcome::applied)
                check(preview.send(Control::resize, "worker_resize") == Dispatch::applied, "Worker resize did not reach the document");
        });
        check(completions.size() == 1 && completions.back() == "applied", "Live worker completion did not apply once");
        checkpoints.push_back(capture(preview));

        const auto rejected_frame = &preview.frame();
        const auto retained_lifecycle = owner.frame();
        try {
            preview.publish_invalid_document();
        } catch (const dsl::Diagnostic& error) {
            rejected_document = error.code;
        }
        check(rejected_document == "E_LAYOUT" && &preview.frame() == rejected_frame &&
              owner.frame() == retained_lifecycle && !queued.stop_token().stop_requested(),
              "Invalid document changed the published frame, revision, subscriptions or effect");

        auto fail_staging = [&](const char* name) {
            const auto* frame = &preview.frame();
            const auto retained = owner.frame();
            bool rejected = false;
            try {
                (void)preview.send(Control::viewport, name, true);
            } catch (const life::StagedFailure&) {
                rejected = true;
            }
            check(rejected && &preview.frame() == frame && owner.frame() == retained,
                  "Injected staging failure changed the published frame or lifecycle");
        };
        fail_staging("reject_detach");
        check(!old.expired() && !queued.stop_token().stop_requested(), "Rolled-back detach retired active work");

        post_from_worker(sender, queued, 1);
        std::optional<Checkpoint> during_cancel;
        bool old_handle_rejected = false;
        const auto input_before_remove = preview.handle("editor.viewport-toggle");
        const std::stop_callback removing(queued.stop_token(), [&] {
            try {
                during_cancel = capture(preview);
                old_handle_rejected = !owner.add(old, 1) && !input_before_remove.send();
                if (preview.send(Control::dock, "nested") != Dispatch::deferred) during_cancel.reset();
            } catch (...) {
                during_cancel.reset();
            }
        });
        check(preview.send(Control::viewport, "detach") == Dispatch::applied && during_cancel.has_value() &&
              old_handle_rejected && old.expired() && !input_before_remove.send(),
              "Removal did not publish both snapshots and retire the old input before returning");
        checkpoints.push_back(std::move(*during_cancel));
        checkpoints.push_back(capture(preview));
        check(find_node(checkpoints[3].frame, "editor.viewport") == checkpoints[3].frame.nodes.end() &&
              find_node(checkpoints[4].frame, "editor.viewport") == checkpoints[4].frame.nodes.end(),
              "Removed Viewport appeared during deferred dispatch");

        fail_staging("reject_reattach");
        check(owner.lease(viewport_path).expired(), "Failed reattach left a live Viewport");
        check(preview.send(Control::viewport, "reattach") == Dispatch::applied, "Viewport reattach rejected");
        const auto restored = owner.lease(viewport_path);
        restored_generation = restored.generation();
        check(!restored.expired() && restored_generation > old_generation && !owner.add(old, 1),
              "Recreated Viewport reused an expired lease generation");
        checkpoints.push_back(capture(preview));

        post_from_worker(sender, late, 1);
        const auto before_drain = owner.frame();
        const auto* frame_before_drain = &preview.frame();
        owner.drain([&](const auto result) { completions.push_back(outcome(result)); });
        check(completions == std::vector<std::string_view>{"applied", "stale", "stale"} &&
              owner.frame() == before_drain && &preview.frame() == frame_before_drain,
              "Queued or late worker completion reached a replacement Viewport");

        shutdown_ticket = owner.start(restored, 0).value();
        retired_command = preview.handle("editor.dock");
        dropped = shutdown(preview, sender, *shutdown_ticket);
        const auto closed = owner.frame();
        check(closed.cells.empty() && closed.subscriptions == 0 && restored.expired() && !retired_command->send(),
              "Shutdown retained nodes, subscriptions, or command bindings");
    }
    check(!retired_sender->post(*shutdown_ticket, 1) && !retired_command->send(),
          "Destroyed Owner still accepts input");
    auto& out = std::cout;
    out << "{\"schema_version\":1,\"checkpoints\":";
    pc::detail::array(out, checkpoints, [&](const auto& record) {
        out << "{\"revision\":" << record.lifecycle.revision << ",\"subscriptions\":" << record.lifecycle.subscriptions
            << ",\"frame\":";
        pc::detail::frame(out, record.frame);
        out << '}';
    });
    out << ",\"old_generation\":" << old_generation << ",\"restored_generation\":" << restored_generation
        << ",\"worker_outcomes\":";
    pc::detail::array(out, completions, [&](const auto& value) { pc::detail::string(out, value); });
    out << ",\"rejected_document\":";
    pc::detail::string(out, rejected_document);
    out << ",\"staging_rollbacks\":2,\"dropped_on_close\":" << dropped << ",\"subscriptions_after_close\":0}\n";
}
} // namespace

int main(int argc, char** argv) try {
    if (argc == 1) verify(selected_api::editor_document());
    else if (argc == 2) verify(dsl::Parser(editor_study::read_source(argv[1]), argv[1]).parse());
    else throw std::invalid_argument("Usage: gui_phase3_integrated_lifetime [editor.gui]");
    return std::cout ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
