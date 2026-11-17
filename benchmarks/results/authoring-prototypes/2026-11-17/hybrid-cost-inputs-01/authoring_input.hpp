// Generated domain inputs only; no oracle frames.
#pragma once
#include "recording.hpp"
#include <array>
namespace authoring_input {
namespace pc = graphics_ui::prototype_contract;
inline constexpr int initial_volume = 50;
inline constexpr bool initial_notifications = true;
inline constexpr std::string_view initial_language = "\105\156\147\154\151\163\150";
inline constexpr std::string_view initial_username = "\107\165\145\163\164";
inline constexpr bool initial_dark = true;
inline constexpr int initial_save_count = 0;
inline constexpr int expected_volume = 75;
inline constexpr bool expected_notifications = false;
inline constexpr std::string_view expected_language = "\355\225\234\352\265\255\354\226\264";
inline constexpr std::string_view expected_username = "\355\231\215\352\270\270\353\217\231";
inline constexpr bool expected_dark = false;
inline constexpr int expected_save_count = 1;
inline constexpr int settings_width = 1000;
inline constexpr int settings_height = 700;
inline constexpr int dashboard_width = 1440;
inline constexpr int dashboard_height = 900;
inline constexpr int breakpoint = 900;
inline constexpr int control_height = 32;
inline constexpr std::string_view connection_error = "\103\157\156\156\145\143\164\151\157\156\040\154\157\163\164";
inline constexpr int settings_margin = 24;
inline constexpr int settings_first_control_y = 80;
inline constexpr int settings_control_pitch = 56;
inline constexpr int dashboard_margin = 24;
inline constexpr int dashboard_card_top = 100;
inline constexpr int dashboard_card_height = 80;
inline constexpr int dashboard_gap = 16;
inline constexpr int dashboard_narrow_width = 800;
inline constexpr int change_gap = 20;
inline constexpr int change_wide_columns = 4;
inline constexpr int change_narrow_columns = 2;
inline constexpr std::string_view change_label_separator = "\040\075\040";
inline constexpr std::string_view change_card_id = "\154\141\164\145\156\143\171";
inline constexpr std::string_view change_card_title = "\114\141\164\145\156\143\171";
inline constexpr int change_card_initial_value = 24;
inline constexpr int change_card_updated_value = 42;
inline constexpr std::string_view change_button_id = "\144\141\163\150\142\157\141\162\144\056\165\160\144\141\164\145\055\154\141\164\145\156\143\171";
inline constexpr std::string_view change_button_text = "\125\160\144\141\164\145\040\154\141\164\145\156\143\171";
inline constexpr int change_button_x = 24;
inline constexpr int change_button_y = 500;
inline constexpr int change_button_width = 180;
inline constexpr int change_button_height = 32;
#ifdef GUI_AUTHORING_COMPONENT_CHANGE
inline constexpr bool component_change = true;
inline constexpr int expected_frames = 18;
#else
inline constexpr bool component_change = false;
inline constexpr int expected_frames = 17;
#endif
inline const std::map<std::string, std::string> fixture_sha256 = {
{"\146\151\170\164\165\162\145\163\057\141\165\164\150\157\162\151\156\147\055\160\162\157\164\157\164\171\160\145\163\056\152\163\157\156", "\070\144\143\060\144\062\146\061\060\066\065\143\060\141\144\061\065\063\064\146\067\146\145\144\145\142\142\064\143\142\145\142\066\146\066\070\066\145\061\142\071\142\071\062\061\145\062\071\142\142\141\062\063\062\143\141\062\143\064\144\145\066\146\071"},
{"\146\151\170\164\165\162\145\163\057\163\145\164\164\151\156\147\163\056\152\163\157\156", "\067\142\144\142\060\141\142\141\062\061\142\067\070\141\061\065\063\146\146\062\070\067\067\066\064\070\070\141\067\143\142\065\063\065\145\065\063\060\067\142\060\066\070\141\065\065\061\062\144\071\067\071\141\070\145\071\063\070\145\141\144\067\067\070"},
{"\146\151\170\164\165\162\145\163\057\144\141\163\150\142\157\141\162\144\056\152\163\157\156", "\071\060\067\070\142\066\066\144\061\067\145\145\143\066\143\070\145\065\144\142\143\065\146\143\060\060\066\070\071\071\141\064\145\142\070\143\070\063\142\065\141\066\144\070\141\062\066\146\064\061\067\142\071\141\063\144\060\070\146\143\063\067\142\062"},
{"\146\151\170\164\165\162\145\163\057\164\157\153\145\156\163\056\152\163\157\156", "\145\067\070\142\060\146\145\146\066\145\062\144\070\064\062\143\066\063\063\143\142\144\071\144\066\141\067\071\060\060\146\064\142\142\060\070\065\142\062\070\065\063\142\064\071\145\071\067\062\060\060\070\065\061\144\070\141\146\146\064\064\142\063\066"},
#ifdef GUI_AUTHORING_COMPONENT_CHANGE
{"\146\151\170\164\165\162\145\163\057\141\165\164\150\157\162\151\156\147\055\143\157\155\160\157\156\145\156\164\055\143\150\141\156\147\145\056\152\163\157\156", "\145\070\143\066\141\064\060\066\143\145\067\141\146\070\070\062\146\142\142\142\065\071\063\063\070\071\145\142\060\064\063\143\064\065\070\146\061\145\070\144\063\071\060\065\066\063\061\064\143\141\065\146\067\066\146\141\146\064\067\146\143\067\060\141"},
#endif
};
inline const std::map<std::string, std::string> dark = {
{"\142\141\143\153\147\162\157\165\156\144", "\043\061\065\061\071\062\062"},
{"\163\165\162\146\141\143\145", "\043\062\062\062\071\063\070"},
{"\164\145\170\164", "\043\145\145\146\062\146\071"},
{"\141\143\143\145\156\164", "\043\067\064\142\070\146\146"},
{"\145\162\162\157\162", "\043\146\146\070\061\070\061"},
};
inline const std::map<std::string, std::string> light = {
{"\142\141\143\153\147\162\157\165\156\144", "\043\146\063\146\066\146\142"},
{"\163\165\162\146\141\143\145", "\043\146\146\146\146\146\146"},
{"\164\145\170\164", "\043\061\070\062\062\063\065"},
{"\141\143\143\145\156\164", "\043\062\065\066\142\143\064"},
{"\145\162\162\157\162", "\043\142\064\062\063\063\065"},
};
struct Event { std::string action; pc::Value value; bool accepted; };
inline std::vector<Event> settings_events() { return {
{"\163\145\164\137\166\157\154\165\155\145", std::int64_t(75), false},
{"\163\145\164\137\156\157\164\151\146\151\143\141\164\151\157\156\163", false, false},
{"\163\145\164\137\154\141\156\147\165\141\147\145", std::string("\355\225\234\352\265\255\354\226\264"), false},
{"\163\145\164\137\165\163\145\162\156\141\155\145", std::string(""), false},
{"\163\141\166\145", std::monostate{}, false},
{"\163\145\164\137\165\163\145\162\156\141\155\145", std::string("\355\231\215\352\270\270\353\217\231"), false},
{"\163\145\164\137\144\141\162\153", false, false},
{"\163\141\166\145", std::monostate{}, true},
}; }
struct Card { std::string id, title; int value; };
inline std::vector<Card> cards() { return {
{"\160\162\157\152\145\143\164\163", "\120\162\157\152\145\143\164\163", 12},
{"\141\143\164\151\166\145\055\152\157\142\163", "\101\143\164\151\166\145\040\152\157\142\163", 3},
{"\143\157\155\160\154\145\164\145\144", "\103\157\155\160\154\145\164\145\144", 48},
}; }
#ifdef GUI_AUTHORING_COMPONENT_CHANGE
inline constexpr std::array<std::string_view, 8> dashboard_events = {
"\154\157\141\144\151\156\147\137\164\157\137\162\145\141\144\171",
"\165\160\144\141\164\145\137\154\141\164\145\156\143\171",
"\165\160\144\141\164\145\137\160\162\157\152\145\143\164\163",
"\162\145\166\145\162\163\145\137\143\141\162\144\163",
"\162\145\163\151\172\145\137\070\060\060",
"\163\167\151\164\143\150\137\154\151\147\150\164",
"\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162",
"\162\145\164\162\171",
};
#else
inline constexpr std::array<std::string_view, 7> dashboard_events = {
"\154\157\141\144\151\156\147\137\164\157\137\162\145\141\144\171",
"\165\160\144\141\164\145\137\160\162\157\152\145\143\164\163",
"\162\145\166\145\162\163\145\137\143\141\162\144\163",
"\162\145\163\151\172\145\137\070\060\060",
"\163\167\151\164\143\150\137\154\151\147\150\164",
"\143\157\156\156\145\143\164\151\157\156\137\145\162\162\157\162",
"\162\145\164\162\171",
};
#endif
}
