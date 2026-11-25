#include <graphics-ui/core/text.hpp>

#include <array>
#include <charconv>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace graphics_ui::core;
using Bytes = std::vector<std::size_t>;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void appendScalar(std::string& value, char32_t scalar) {
    if (scalar <= 0x7f) {
        value.push_back(static_cast<char>(scalar));
        return;
    }
    const unsigned trails = scalar <= 0x7ff ? 1u : scalar <= 0xffff ? 2u : 3u;
    const auto marker = std::array{0, 0xc0, 0xe0, 0xf0}[trails];
    value.push_back(static_cast<char>(marker | (scalar >> (trails * 6))));
    for (auto left = trails; left != 0; --left)
        value.push_back(static_cast<char>(0x80 | ((scalar >> ((left - 1) * 6)) & 0x3f)));
}

void conformance(const char* path) {
    std::ifstream data(path, std::ios::binary);
    require(data.good(), "Could not open Unicode test corpus");
    constexpr std::string_view divide = "\xc3\xb7", join = "\xc3\x97";
    std::string line;
    std::size_t line_number{}, checked{};
    while (std::getline(data, line)) {
        ++line_number;
        if (const auto comment = line.find('#'); comment != std::string::npos) line.resize(comment);
        std::istringstream tokens(line);
        std::string text, token;
        Bytes graphemes, scalars{0};
        bool need_marker = true;
        while (tokens >> token) {
            if (need_marker) {
                require(token == divide || token == join, "Expected break marker at line " + std::to_string(line_number));
                if (token == divide) graphemes.push_back(text.size());
            } else {
                unsigned scalar{};
                const auto parsed = std::from_chars(token.data(), token.data() + token.size(), scalar, 16);
                require(parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size() && scalar <= 0x10ffff &&
                        !(scalar >= 0xd800 && scalar <= 0xdfff), "Invalid scalar at line " + std::to_string(line_number));
                appendScalar(text, static_cast<char32_t>(scalar));
                scalars.push_back(text.size());
            }
            need_marker = !need_marker;
        }
        if (text.empty()) continue;
        require(!need_marker && !graphemes.empty() && graphemes.front() == 0 && graphemes.back() == text.size(),
                "Invalid test sequence at line " + std::to_string(line_number));
        const auto result = textBoundaries(text);
        require(result && result->scalars == scalars && result->graphemes == graphemes,
                "Wrong boundaries at GraphemeBreakTest line " + std::to_string(line_number));
        ++checked;
    }
    require(data.eof() && checked == 766 && grapheme_unicode_version == "17.0.0", "Unicode 17 test input was incomplete");
    std::cout << "{\"unicode\":\"" << grapheme_unicode_version << "\",\"corpus_cases\":" << checked << "}\n";
}

void offsetsAndInvalidInputs() {
    const auto empty = textBoundaries("").value();
    require(empty.scalars == Bytes{0} && empty.graphemes == Bytes{0}, "Missing empty boundary");
    const auto mixed = textBoundaries("A" "e\xcc\x81" "\xea\xb0\x80" "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb").value();
    require(mixed.scalars == Bytes{0, 1, 2, 4, 7, 11, 14, 18} && mixed.graphemes == Bytes{0, 1, 4, 7, 18},
            "Offsets confused UTF-8 bytes, scalar boundaries and clusters");
    const auto embedded = textBoundaries(std::string_view("a\0\r\nb", 5)).value();
    require(embedded.scalars == Bytes{0, 1, 2, 3, 4, 5} && embedded.graphemes == Bytes{0, 1, 2, 4, 5},
            "An embedded NUL or CR/LF lost its byte boundaries");
    for (const auto invalid : {"\x80", "\xc0\x80", "\xc2", "\xe0\x9f\x80", "\xed\xa0\x80",
                               "\xf0\x8f\xbf\xbf", "\xf4\x90\x80\x80", "\xf4\x8f\xbf", "\xff"}) {
        require(textBoundaries(std::string("prefix") + invalid) == std::unexpected(ErrorCode::invalid_argument),
                "Ill-formed UTF-8 produced a partial boundary index");
    }
    std::string long_marks = "a";
    for (int i = 0; i < 32'768; ++i) appendScalar(long_marks, 0x0301);
    const auto marks = textBoundaries(long_marks).value();
    require(marks.scalars.size() == 32'770 && marks.graphemes == Bytes{0, long_marks.size()},
            "Extending characters produced extra boundaries");
    std::string flags;
    for (int i = 0; i < 8'193; ++i) appendScalar(flags, 0x1f1e6);
    const auto regional = textBoundaries(flags).value();
    require(regional.graphemes.size() == 4098 && regional.graphemes[4096] == 32'768 &&
            regional.graphemes.back() == flags.size(), "Regional indicator pairing lost its parity");
}
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "Pass the path to the pinned GraphemeBreakTest.txt");
        offsetsAndInvalidInputs();
        conformance(argv[1]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
