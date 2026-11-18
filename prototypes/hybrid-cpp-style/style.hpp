#pragma once
#include "recording.hpp"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <set>

namespace graphics_ui::hybrid {
namespace pc = prototype_contract;
struct Position { int line = 1, column = 1; };
class StyleError : public std::runtime_error {
public:
    std::string file, code, message;
    Position at;
    StyleError(std::string source, Position position, std::string category, std::string text)
        : std::runtime_error(source + ':' + std::to_string(position.line) + ':' + std::to_string(position.column) + ": " + category + ": " + text),
          file(std::move(source)), code(std::move(category)), message(std::move(text)), at(position) {}
};
struct Role { std::string fill, ink; bool operator==(const Role&) const = default; };
struct Sheet {
    std::map<std::string, int> layout;
    std::map<std::string, std::map<std::string, std::string>> themes;
    std::map<std::string, Role> roles;
    bool operator==(const Sheet&) const = default;
    int metric(const std::string& name) const { return layout.at(name); }
    const Role& role(const std::string& name) const { auto found = roles.find(name); return found == roles.end() ? roles.at("default") : found->second; }
};
inline const std::map<std::string, bool> metric_names = {
    {"margin", false}, {"line_height", true}, {"settings_title_y", false}, {"settings_control_y", false}, {"settings_pitch", true},
    {"settings_save_y", false}, {"settings_save_width", true}, {"settings_error_y", false}, {"dashboard_status_y", false},
    {"dashboard_card_y", false}, {"dashboard_card_height", true}, {"dashboard_gap", false}, {"dashboard_breakpoint", true},
    {"dashboard_columns", true}, {"dashboard_narrow_columns", true}, {"dashboard_error_y", false}, {"dashboard_retry_y", false}, {"dashboard_retry_width", true}};
// Optional to the language; a composition that uses them must require them in its preflight.
inline const std::map<std::string, bool> component_metric_names = {
    {"dashboard_update_x", false}, {"dashboard_update_y", false}, {"dashboard_update_width", true}, {"dashboard_update_height", true}};
inline const std::map<std::string, bool> dynamic_metric_names = {
    {"dynamic_title_width", true}, {"dynamic_row_y", false}, {"dynamic_row_pitch", true}, {"dynamic_row_width", true},
    {"dynamic_row_height", true}, {"dynamic_button_x", false}, {"dynamic_button_width", true}};
inline const std::map<std::string, bool> local_metric_names = {
    {"local_left_x", false}, {"local_right_x", false}, {"local_row_y", false}, {"local_row_pitch", true},
    {"local_counter_width", true}, {"local_counter_height", true}, {"local_button_offset", false}, {"local_button_width", true}};
inline const std::map<std::string, bool> nested_metric_names = {
    {"nested_owner_y", false}, {"nested_owner_width", true}, {"nested_first_y", false}, {"nested_pitch", true}, {"nested_indent", false},
    {"nested_counter_width", true}, {"nested_counter_height", true}, {"nested_button_offset", false}, {"nested_button_width", true}};
inline const std::set<std::string> color_names = {"background", "surface", "text", "accent", "error"};
inline const std::set<std::string> widget_roles = {"canvas", "label", "slider", "toggle", "combo", "input", "button", "error", "metric"};

class StyleParser {
    struct Token { std::string value, kind; Position at; };
    std::string file_;
    std::vector<Token> tokens_;
    std::size_t cursor_{};
    [[noreturn]] void fail(Position at, const std::string& code, const std::string& text) const { throw StyleError(file_, at, code, text); }
    const Token& current() const { return tokens_.at(cursor_); }
    Token take(const std::string& kind) {
        if (current().kind != kind) fail(current().at, "E_STYLE_PARSE", "expected " + kind);
        return tokens_.at(cursor_++);
    }
    Token literal(const std::string& value) {
        if (current().value != value) fail(current().at, "E_STYLE_PARSE", "expected '" + value + "'");
        return tokens_.at(cursor_++);
    }
    bool end_block() const { return current().value == "}"; }
public:
    StyleParser(std::string_view source, std::string file) : file_(std::move(file)) {
        if (source.size() > 65536) fail({}, "E_STYLE_LIMIT", "style exceeds 65536 bytes");
        try { (void)research::utf8_length(source); } catch (const std::invalid_argument&) { fail({}, "E_STYLE_UTF8", "invalid UTF-8 style"); }
        Position at; std::size_t offset = 0;
        const auto advance = [&] { char c = source[offset++]; if (c == '\n') { ++at.line; at.column = 1; } else ++at.column; return c; };
        const auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
        const auto digit = [](char c) { return c >= '0' && c <= '9'; };
        while (offset < source.size()) {
            const char c = source[offset];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { advance(); continue; }
            if (c == '/' && offset + 1 < source.size() && source[offset + 1] == '/') { while (offset < source.size() && source[offset] != '\n') advance(); continue; }
            const Position begin = at; std::string value, kind;
            if (alpha(c)) { kind = "name"; while (offset < source.size() && (alpha(source[offset]) || digit(source[offset]))) value += advance(); }
            else if (digit(c)) { kind = "integer"; while (offset < source.size() && digit(source[offset])) value += advance(); }
            else if (c == '#') { kind = "color"; value += advance(); while (offset < source.size() && (alpha(source[offset]) || digit(source[offset]))) value += advance(); }
            else if (std::string_view("{}:;").find(c) != std::string_view::npos) { kind = "symbol"; value += advance(); }
            else fail(begin, "E_STYLE_PARSE", "unexpected character");
            tokens_.push_back({std::move(value), std::move(kind), begin});
            if (tokens_.size() > 4096) fail(begin, "E_STYLE_LIMIT", "style exceeds 4096 tokens");
        }
        tokens_.push_back({"", "end", at});
    }
    Sheet parse() {
        Sheet result; literal("style"); auto version = take("integer");
        if (version.value != "1") fail(version.at, "E_STYLE_VERSION", "expected style version 1");
        literal(";"); bool layout_seen = false;
        while (current().kind != "end") {
            auto section = take("name");
            if (section.value == "layout") {
                if (layout_seen) fail(section.at, "E_STYLE_DUP", "duplicate layout");
                layout_seen = true; literal("{");
                while (!end_block()) {
                    auto key = take("name");
                    if (!metric_names.contains(key.value) && !component_metric_names.contains(key.value) && !dynamic_metric_names.contains(key.value) && !local_metric_names.contains(key.value) && !nested_metric_names.contains(key.value))
                        fail(key.at, "E_STYLE_NAME", "unknown layout." + key.value);
                    if (result.layout.contains(key.value)) fail(key.at, "E_STYLE_DUP", "duplicate layout." + key.value);
                    literal(":"); auto number = take("integer"); int value{};
                    auto parsed = std::from_chars(number.value.data(), number.value.data() + number.value.size(), value);
                    const int maximum = key.value == "dashboard_columns" || key.value == "dashboard_narrow_columns" ? 64 : 1048576;
                    const bool positive = metric_names.contains(key.value) ? metric_names.at(key.value)
                        : component_metric_names.contains(key.value) ? component_metric_names.at(key.value)
                        : dynamic_metric_names.contains(key.value) ? dynamic_metric_names.at(key.value)
                        : local_metric_names.contains(key.value) ? local_metric_names.at(key.value) : nested_metric_names.at(key.value);
                    if (parsed.ec != std::errc{} || value > maximum || (positive && value == 0)) fail(number.at, "E_STYLE_RANGE", "invalid layout." + key.value);
                    literal(";"); result.layout.emplace(key.value, value);
                }
                const auto close = literal("}");
                for (const auto& [key, positive] : metric_names) { (void)positive; if (!result.layout.contains(key)) fail(close.at, "E_STYLE_REQUIRED", "missing layout." + key); }
            } else if (section.value == "theme") {
                auto name = take("name");
                if (name.value != "dark" && name.value != "light") fail(name.at, "E_STYLE_NAME", "unknown theme " + name.value);
                if (result.themes.contains(name.value)) fail(name.at, "E_STYLE_DUP", "duplicate theme " + name.value);
                std::map<std::string, std::string> colors; literal("{");
                while (!end_block()) {
                    auto key = take("name");
                    if (!color_names.contains(key.value)) fail(key.at, "E_STYLE_NAME", "unknown color " + key.value);
                    if (colors.contains(key.value)) fail(key.at, "E_STYLE_DUP", "duplicate color " + key.value);
                    literal(":"); auto color = take("color");
                    if (color.value.size() != 7 || !std::all_of(color.value.begin() + 1, color.value.end(), [](char c) {
                        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                    })) fail(color.at, "E_STYLE_COLOR", "expected #rrggbb");
                    literal(";"); colors.emplace(key.value, color.value);
                }
                const auto close = literal("}");
                for (const auto& key : color_names) if (!colors.contains(key)) fail(close.at, "E_STYLE_REQUIRED", "missing color " + key);
                result.themes.emplace(name.value, std::move(colors));
            } else if (section.value == "rule") {
                auto name = take("name");
                if (name.value != "default" && !widget_roles.contains(name.value)) fail(name.at, "E_STYLE_NAME", "unknown role " + name.value);
                if (result.roles.contains(name.value)) fail(name.at, "E_STYLE_DUP", "duplicate rule " + name.value);
                std::map<std::string, std::string> properties; literal("{");
                while (!end_block()) {
                    auto key = take("name");
                    if (key.value != "fill" && key.value != "ink") fail(key.at, "E_STYLE_NAME", "unknown role property " + key.value);
                    if (properties.contains(key.value)) fail(key.at, "E_STYLE_DUP", "duplicate role property " + key.value);
                    literal(":"); auto color = take("name");
                    if (!color_names.contains(color.value)) fail(color.at, "E_STYLE_NAME", "unknown palette reference " + color.value);
                    literal(";"); properties.emplace(key.value, color.value);
                }
                const auto close = literal("}");
                for (const std::string key : {"fill", "ink"}) if (!properties.contains(key)) fail(close.at, "E_STYLE_REQUIRED", "missing role property " + key);
                result.roles.emplace(name.value, Role{properties.at("fill"), properties.at("ink")});
            } else fail(section.at, "E_STYLE_NAME", "unknown section " + section.value);
        }
        if (!layout_seen) fail(current().at, "E_STYLE_REQUIRED", "missing layout");
        for (const std::string name : {"dark", "light"}) if (!result.themes.contains(name)) fail(current().at, "E_STYLE_REQUIRED", "missing theme " + name);
        for (const std::string name : {"default", "canvas", "button", "error"}) if (!result.roles.contains(name)) fail(current().at, "E_STYLE_REQUIRED", "missing rule " + name);
        return result;
    }
};

class Styles {
    std::shared_ptr<const Sheet> current_;
    std::uint64_t revision_{}, attempts_{}, successes_{};
    std::function<void(const Sheet&)> validate_;
public:
    explicit Styles(const std::filesystem::path& path, std::function<void(const Sheet&)> validate = {}) : validate_(std::move(validate)) { reload_file(path); }
    void reload(std::string_view bytes, const std::string& file) {
        ++attempts_; auto next = std::make_shared<const Sheet>(StyleParser(bytes, file).parse());
        try { if (validate_) validate_(*next); } catch (const std::exception& error) { throw StyleError(file, {}, "E_STYLE_LAYOUT", error.what()); }
        if (!current_ || *current_ != *next) { current_ = std::move(next); ++revision_; }
        ++successes_;
    }
    void reload_file(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        if (!input) { ++attempts_; throw StyleError(path.string(), {}, "E_STYLE_IO", "cannot read style file"); }
        // Bound the read before allocating an arbitrarily large source buffer.
        std::string bytes(65537, '\0'); input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())); bytes.resize(static_cast<std::size_t>(input.gcount()));
        if (input.bad()) { ++attempts_; throw StyleError(path.string(), {}, "E_STYLE_IO", "cannot read style file"); }
        reload(bytes, path.string());
    }
    const Sheet& sheet() const { return *current_; }
    std::shared_ptr<const Sheet> snapshot() const { return current_; }
    std::uint64_t revision() const { return revision_; }
    std::uint64_t attempts() const { return attempts_; }
    std::uint64_t successes() const { return successes_; }
};
}
