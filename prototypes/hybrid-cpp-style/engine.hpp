#pragma once
#include "style.hpp"
#include <limits>
#ifdef GUI_HYBRID_INPUT_STUDY
#include <optional>
#endif
#if defined(GUI_HYBRID_PREFLIGHT_INPUT) && !defined(GUI_HYBRID_INPUT_STUDY)
#error "Hybrid preflight input requires explicit study metadata"
#endif
#ifdef GUI_MODEL_COPY_COUNTS
#include "transaction_probe.hpp"
#endif

namespace graphics_ui::hybrid {
template<class Model> struct Widget {
    pc::Node node;
    std::function<void(Model&, const pc::Value&)> input;
#ifdef GUI_HYBRID_INPUT_STUDY
    std::optional<std::size_t> input_type;
#endif
};
#ifdef GUI_HYBRID_INPUT_STUDY
// Explicit event metadata, independent of the displayed node value. Untyped callbacks remain valid.
template<class T, class Model> Widget<Model> typed_input(Widget<Model> widget) {
    widget.input_type = pc::Value{std::in_place_type<T>}.index(); return widget;
}
#endif
template<class Model> struct Description {
    std::string workload;
    int width{}, height{};
    bool dark = true;
    std::vector<Widget<Model>> widgets;
};
template<class Model> void validate_description(const Description<Model>& description) {
    const auto coordinate = [](int n) { return n >= 0 && n <= 1048576; };
    if (description.width <= 0 || description.height <= 0 || !coordinate(description.width) || !coordinate(description.height)) throw std::invalid_argument("invalid Hybrid viewport");
    if (description.widgets.size() > 4096) throw std::invalid_argument("Hybrid node limit exceeded");
    std::set<std::string> ids;
    for (const auto& widget : description.widgets) {
        const auto& node = widget.node; const auto& r = node.bounds;
        if (node.id.empty() || !ids.insert(node.id).second) throw std::invalid_argument("duplicate/empty Hybrid ID");
        if (!widget_roles.contains(node.role)) throw std::invalid_argument("unknown Hybrid widget role");
        if (!coordinate(r.x) || !coordinate(r.y) || !coordinate(r.width) || !coordinate(r.height) || r.width == 0 || r.height == 0)
            throw std::invalid_argument("invalid Hybrid bounds");
        (void)research::utf8_length(node.text);
#ifdef GUI_HYBRID_INPUT_STUDY
        if (widget.input_type && (!widget.input || *widget.input_type >= std::variant_size_v<pc::Value>))
            throw std::invalid_argument("invalid Hybrid event type metadata");
#endif
    }
}
template<class Model> class View {
    using Compose = std::function<Description<Model>(const Model&, const Sheet&)>;
    struct Owner {
        Model model;
        std::shared_ptr<Styles> styles;
        Compose compose;
        std::uint64_t revision{}, rendered_revision{}, epoch{}, style_revision{};
        std::uint64_t frames{};
        bool prepared = false;
        pc::Frame frame;
        struct Handler {
            std::function<void(Model&, const pc::Value&)> callback;
#ifdef GUI_HYBRID_INPUT_STUDY
            std::optional<std::size_t> input_type;
#endif
        };
        std::map<std::string, Handler> handlers;
        template<class Edit> void mutate(Edit edit) {
#ifdef GUI_MODEL_COPY_COUNTS
            transaction_probe::attempt();
#endif
            Model next = model;
#ifdef GUI_MODEL_COPY_COUNTS
            transaction_probe::copied(next);
#endif
            edit(next); next.validate(); model = std::move(next); ++revision;
        }
    };
    std::shared_ptr<Owner> owner_;
    Owner& owner() const { if (!owner_) throw std::logic_error("Moved-from Hybrid View"); return *owner_; }
public:
    class Handle {
        std::weak_ptr<Owner> owner_;
        std::string id_;
        std::uint64_t epoch_;
        friend class View;
        Handle(std::weak_ptr<Owner> owner, std::string id, std::uint64_t epoch) : owner_(std::move(owner)), id_(std::move(id)), epoch_(epoch) {}
    public:
        bool send(const pc::Value& value = {}) const {
            auto active = owner_.lock();
            if (!active || !active->prepared || active->epoch != epoch_ || active->revision != active->rendered_revision
                || active->style_revision != active->styles->revision()) return false;
            auto found = active->handlers.find(id_); if (found == active->handlers.end()) return false;
            auto node = std::find_if(active->frame.nodes.begin(), active->frame.nodes.end(), [&](const auto& node) { return node.id == id_; });
            if (node == active->frame.nodes.end() || !node->enabled) return false;
#ifdef GUI_HYBRID_PREFLIGHT_INPUT
            if (found->second.input_type && *found->second.input_type != value.index())
                throw std::invalid_argument("Hybrid event type mismatch");
#endif
            auto callback = found->second.callback; active->mutate([&](Model& model) { callback(model, value); }); return true;
        }
    };
    View(Model initial, std::shared_ptr<Styles> styles, Compose compose) {
        initial.validate(); if (!styles || !compose) throw std::invalid_argument("Missing Hybrid style/composer");
        owner_ = std::make_shared<Owner>(Owner{std::move(initial), std::move(styles), std::move(compose)});
    }
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    View(View&&) noexcept = default;
    View& operator=(View&&) noexcept = default;
    const Model& model() const { return owner().model; }
    template<class Edit> void mutate(Edit edit) { (void)owner(); auto active = owner_; active->mutate(std::move(edit)); }
    Handle handle(std::string id) const { return Handle(owner_, std::move(id), owner().epoch); }
    void prepare(int sequence, std::string event) {
        (void)owner(); auto lifetime = owner_; auto& active = *lifetime;
        const auto sheet = active.styles->snapshot(); const auto version = active.styles->revision();
        auto description = active.compose(active.model, *sheet); validate_description(description);
        pc::Frame frame{description.workload, sequence, std::move(event), description.width, description.height, {}, {}};
        const auto& colors = sheet->themes.at(description.dark ? "dark" : "light");
        std::map<std::string, typename Owner::Handler> handlers;
        for (auto& widget : description.widgets) {
            auto& node = widget.node; const auto& role = sheet->role(node.role);
            frame.paint.push_back({"fill_rect", node.id, node.bounds, colors.at(role.fill), ""});
            if (!node.text.empty()) frame.paint.push_back({"text", node.id, node.bounds, colors.at(role.ink), node.text});
            if (widget.input) handlers.emplace(node.id, typename Owner::Handler{std::move(widget.input)
#ifdef GUI_HYBRID_INPUT_STUDY
                , widget.input_type
#endif
            });
            frame.nodes.push_back(std::move(node));
        }
        if (active.styles->revision() != version) throw std::logic_error("Hybrid style changed during composition");
        active.frame = std::move(frame); active.handlers = std::move(handlers); active.rendered_revision = active.revision;
        active.style_revision = version; ++active.epoch; ++active.frames; active.prepared = true;
    }
    pc::Frame record_prepared() const {
        const auto& active = owner();
        if (!active.prepared || active.rendered_revision != active.revision || active.style_revision != active.styles->revision()) throw std::logic_error("Hybrid View requires prepare");
        return active.frame;
    }
    pc::Frame frame(int sequence, std::string event) { prepare(sequence, std::move(event)); return record_prepared(); }
    std::uint64_t frames() const { return owner().frames; }
#ifdef GUI_HYBRID_INPUT_STUDY
    std::size_t typed_input_count() const {
        return std::count_if(owner().handlers.begin(), owner().handlers.end(), [](const auto& entry) { return entry.second.input_type.has_value(); });
    }
#endif
};
template<class T> const T& input_value(const pc::Value& value) {
    auto typed = std::get_if<T>(&value); if (!typed) throw std::invalid_argument("Hybrid event type mismatch"); return *typed;
}
}
