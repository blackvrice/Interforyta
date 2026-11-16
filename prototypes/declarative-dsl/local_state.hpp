#pragma once
#include "local_state_domain.hpp"
#ifdef GUI_DSL_AOT
#include "generated_renderers.hpp"
#else
#include "local_state_source.hpp"
#endif

namespace graphics_ui::declarative_dsl {
class LocalComponents {
public:
    Session view;
    explicit LocalComponents(std::vector<local_input::Prop> props = local_input::items())
#ifdef GUI_DSL_AOT
        : view(generated::compiled_local_state(), local_state_environment(props), local_state_declaration(), local_state_actions()) {}
#else
        : view(local_source::source, "local_state.gui", local_state_environment(props), local_state_declaration(), local_state_actions()) {}
#endif
    void reset(const std::string& scope, const std::string& key) { view.act("reset_local", scope + ':' + key); }
    void mutate(const local_input::Event& event) { view.act(event.event); }
    auto handle(const std::string& scope, const std::string& key) { return view.handle("local." + scope + ".increment." + key); }
    std::vector<local_input::Prop> props() const {
        std::vector<local_input::Prop> result;
        for (const auto& row : view.environment().collections.at("items")) result.push_back({std::get<std::string>(row.at("id")), std::get<std::string>(row.at("title"))});
        return result;
    }
    std::vector<local_input::Cell> cells() const {
        std::vector<local_input::Cell> result;
        for (const std::string scope : {"left", "right"}) for (const auto& row : view.environment().collections.at(scope + "_rows"))
            result.push_back({scope, std::get<std::string>(row.at("id")), std::get<std::int64_t>(row.at("count")), std::get<std::int64_t>(row.at("generation"))});
        return result;
    }
    std::array<std::int64_t, 3> stats() const {
        const auto& env = view.environment();
        return {std::get<std::int64_t>(env.values.at("local_generation")), std::get<std::int64_t>(env.values.at("local_released")),
                static_cast<std::int64_t>(env.collections.at("left_rows").size() + env.collections.at("right_rows").size())};
    }
    pc::Frame frame(int sequence, std::string event) { return view.frame(sequence, std::move(event)); }
};
}
