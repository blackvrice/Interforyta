#include "../../examples/headless/example.hpp"

#include <graphics-ui/core/document_ir.hpp>

#include <array>
#include <cstdio>
#include <iostream>
#include <limits>
#include <locale>
#include <unordered_map>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
using namespace graphics_ui::example;
constexpr std::size_t preview_limit = 1024 * 1024;

void jsonString(std::ostream& out, std::string_view value) {
    constexpr std::string_view hex = "0123456789abcdef";
    out << '"';
    for (const char character : value) {
        const auto byte = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') out << '\\' << character;
        else if (byte < 32) out << "\\u00" << hex[byte >> 4] << hex[byte & 15];
        else out << character;
    }
    out << '"';
}

void jsonRect(std::ostream& out, const LayoutRect& value) {
    out << '[' << value.x << ',' << value.y << ',' << value.width << ',' << value.height << ']';
}

StateValue sampleValue(const DocumentIrField& field) {
    switch (field.type) {
    case StateType::boolean: return true;
    case StateType::integer: return std::int64_t{};
    case StateType::number: return 0.0;
    case StateType::text: return '[' + field.name + ']';
    }
    throw std::runtime_error("Unknown preview field type");
}

DocumentHost previewHost(StateStore& store, const DocumentIr& ir) {
    DocumentHost host;
    for (const auto& field : ir.fields) {
        auto value = sampleValue(field);
        auto registered = field.dependencies ?
            store.defineComputed(field.type, [sample = std::move(value)](const StateReader&) -> Result<StateValue> {
                return sample;
            }) : store.define(std::move(value));
        host.fields.push_back({field.name, checked(registered, "register preview field")});
    }
    for (const auto& command : ir.commands) {
        if (!command.argument) host.commands.push_back({command.name, DocumentCommand::Invoke{[] { return Result<void>{}; }}, {}});
        else if (command.argument == StateType::text && command.writes) {
            const auto& field = host.fields[*command.writes];
            host.commands.push_back({command.name, DocumentCommand::Edit{[&store, target = field.field](std::string_view value) -> Result<void> {
                const auto result = store.transact(std::array{StateWrite{target, std::string(value)}});
                if (!result) return std::unexpected(result.error());
                return {};
            }}, field.name});
        }
    }
    return host;
}

void printPreview(const DocumentSession& session, const RenderRecording& recording,
                  const std::unordered_map<std::uint64_t, std::string_view>& ids) {
    auto& out = std::cout;
    const auto boxes = session.layout().boxes();
    out << "{\"canvas\":";
    jsonRect(out, boxes.front().bounds);
    out << ",\"boxes\":[";
    bool comma{};
    for (const auto& box : boxes) {
        if (comma) out << ',';
        comma = true;
        out << "{\"id\":";
        jsonString(out, ids.at(box.component.generation()));
        out << ",\"bounds\":";
        jsonRect(out, box.bounds);
        out << ",\"hit\":";
        jsonRect(out, box.hit_bounds);
        out << '}';
    }
    out << "],\"draws\":[";
    comma = false;
    for (const auto& item : recording.draws()) {
        const auto* text = std::get_if<DrawText>(&item.command);
        const auto* rect = std::get_if<FillRect>(&item.command);
        require(text || rect, "Unsupported draw command in Core Designer preview");
        if (comma) out << ',';
        comma = true;
        out << "{\"rgba\":[";
        color(out, text ? text->color : rect->color) << "],\"bounds\":";
        jsonRect(out, text ? text->bounds : rect->bounds);
        out << ",\"clip\":";
        jsonRect(out, item.visible_bounds);
        if (text) {
            out << ",\"em\":" << text->em_size << ",\"text\":";
            jsonString(out, text->utf8);
        }
        out << '}';
    }
    out << "]}\n";
}
} // namespace

int main() try {
    std::cout.imbue(std::locale::classic());
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
#ifdef _WIN32
    require(_setmode(_fileno(stdin), _O_BINARY) != -1, "Could not select binary standard input");
#endif
    std::string bytes;
    std::array<char, 8192> buffer{};
    while (std::cin.read(buffer.data(), buffer.size()) || std::cin.gcount()) {
        const auto count = static_cast<std::size_t>(std::cin.gcount());
        require(count <= preview_limit - bytes.size(), "Designer preview exceeds the compiled IR limit");
        bytes.append(buffer.data(), count);
    }
    require(std::cin.eof() && !std::cin.bad(), "Could not read compiled document");
    auto ir = checked(loadDocumentIr(std::as_bytes(std::span(bytes))), "load preview IR");
    std::vector<std::string> ids;
    for (const auto& node : ir.document.nodes) ids.push_back(node.id);
    const auto session = checked(DocumentSession::create(std::move(ir.document), [&](StateStore& store) {
        return previewHost(store, ir);
    }), "mount preview");
    checked(session->render({{0, 1024}, {0, 768}}), "render preview");
    MockRenderer renderer;
    checked(renderer.replay(session->display()), "record preview");
    std::unordered_map<std::uint64_t, std::string_view> by_generation;
    for (const auto& id : ids) {
        auto handle = checked(session->find(id), "find preview node");
        require(handle.has_value(), "Preview session lost a document node");
        by_generation.emplace(handle->generation(), id);
    }
    printPreview(*session, *renderer.recording(), by_generation);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
