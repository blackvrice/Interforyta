#include "recording.hpp"
#include <iostream>
#include <limits>
#include <locale>
#include <sstream>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(false)
namespace pc = graphics_ui::prototype_contract;
struct GroupedNumbers : std::numpunct<char> {
    char do_thousands_sep() const override { return ','; }
    std::string do_grouping() const override { return "\3"; }
};

int main() try {
    pc::Trace empty;
    std::ostringstream rejected;
    bool threw = false;
    try { pc::write_trace(rejected, empty); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw && rejected.str().empty());
    empty.kind = pc::Kind::contract_reference;
    std::ostringstream encoded;
    pc::write_trace(encoded, empty);
    CHECK(encoded.str().find("\"candidate\":null") != std::string::npos);
    CHECK(encoded.str().find("\"frames\":[]") != std::string::npos);
    pc::Trace trace;
    trace.candidate = "cpp-builder";
    trace.fixture_sha256 = {{"fixtures/test.json", "test-only"}};
    const std::string escaped = "한글 \"quote\" \\ line\n\t" + std::string(1, '\1');
    trace.frames.push_back({"settings", 0, "initial", 1000, 700,
        {{"root", "canvas", {0, 0, 1000, 700}, "", std::monostate{}, true},
         {"toggle", "toggle", {24, 80, 952, 32}, "Toggle", false, false},
         {"counter", "label", {-7, 136, 952, 32}, "Count", std::numeric_limits<std::int64_t>::max(), true},
         {"name", "input", {24, 192, 952, 32}, escaped, escaped, true}},
        {{"fill_rect", "root", {0, 0, 1000, 700}, "#151922", ""},
         {"text", "name", {24, 192, 952, 32}, "#eef2f9", escaped}}});
    std::ostringstream stream;
    stream.imbue(std::locale(std::locale::classic(), new GroupedNumbers));
    stream << std::hex << std::showbase << std::boolalpha;
    pc::write_trace(stream, trace);
    CHECK(stream.str().find("9223372036854775807") != std::string::npos);
    CHECK(stream.str().find("\\u000a\\u0009\\u0001") != std::string::npos);
    auto invalid = trace;
    invalid.frames[0].nodes[0].text = "\xed\xa0\x80";
    threw = false;
    try { std::ostringstream output; pc::write_trace(output, invalid); }
    catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
    threw = false;
    try { std::ostringstream output; output.setstate(std::ios::badbit); pc::write_trace(output, trace); }
    catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
    // Serialization test vector only, deliberately not a passing candidate trace.
    std::cout << stream.str();
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
