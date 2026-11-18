// Domain inputs only. No expected boxes, measurements, cache hits or timings.
#pragma once
#include <string>
#include <vector>
namespace pure_layout_input {
inline constexpr int wide_width=900;
inline constexpr int narrow_width=400;
inline constexpr int breakpoint=600;
inline constexpr int wide_columns=3;
inline constexpr int narrow_columns=1;
inline constexpr int glyph_width=8;
inline constexpr int line_height=18;
inline constexpr int root_padding=12;
inline constexpr int root_gap=10;
inline constexpr int card_padding=8;
inline constexpr int card_gap=6;
inline constexpr int leaf_padding=4;
inline constexpr int row_gap=5;
inline constexpr int min_width=20;
inline constexpr int max_width=4096;
inline constexpr int warmup_cycles=3;
inline constexpr int sample_cycles=10;
inline const std::string long_title="\103\150\141\156\147\145\144\040\164\151\164\154\145\040\355\225\234\352\270\200\040\162\145\160\145\141\164\145\144\040\143\157\156\164\145\156\164\040\164\157\040\145\170\145\162\143\151\163\145\040\167\162\141\160\160\151\156\147\040\141\156\144\040\151\156\144\145\160\145\156\144\145\156\164\040\167\151\144\164\150\040\151\156\166\141\154\151\144\141\164\151\157\156";
inline const std::vector<std::string> events={"\151\156\151\164\151\141\154","\151\144\154\145","\143\150\141\156\147\145\137\164\151\164\154\145","\150\151\144\145","\163\150\157\167","\162\145\166\145\162\163\145","\156\141\162\162\157\167","\156\141\162\162\157\167\137\151\144\154\145","\143\150\141\156\147\145\137\147\141\160","\143\150\141\156\147\145\137\160\141\144\144\151\156\147","\167\151\144\145","\162\145\152\145\143\164\137\147\141\160","\141\160\160\145\156\144","\145\162\141\163\145"};
inline const std::string protocol_sha256="\146\146\066\062\067\064\144\146\060\145\143\144\060\142\065\065\061\142\064\070\064\060\062\142\146\143\064\061\145\060\062\071\060\071\141\061\066\070\063\064\064\061\061\145\071\071\144\066\061\143\060\060\143\063\062\067\062\144\063\146\062\061\063\143";
}
