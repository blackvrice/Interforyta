#include <graphics-ui/core/resource_compiler.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    using namespace graphics_ui::core;

    std::string input_dir;
    std::string output_aot;
    std::string output_header;
    std::string symbol_name = "kEmbeddedResourceBundle";
    std::string bundle_id = "graphics_ui.bundle";

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto needVal = [&](std::string& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = argv[++i];
            return true;
        };
        if (arg == "--input" && needVal(input_dir)) continue;
        if (arg == "--output-aot" && needVal(output_aot)) continue;
        if (arg == "--output-header" && needVal(output_header)) continue;
        if (arg == "--symbol" && needVal(symbol_name)) continue;
        if (arg == "--bundle-id" && needVal(bundle_id)) continue;
        if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: gui_resource_compiler --input <dir> [--output-aot <file.gurc>] "
                         "[--output-header <file.hpp> --symbol <id>] [--bundle-id <id>]\n";
            return 0;
        }
        std::cerr << "Unknown or incomplete argument: " << arg << "\n";
        return 2;
    }

    if (input_dir.empty()) {
        std::cerr << "Error: --input <dir> is required.\n";
        return 2;
    }

    ResourceCompileOptions opts{};
    opts.bundle_id = bundle_id;
    auto bundle = ResourceCompiler::loadFromDirectory(input_dir, opts);
    if (!bundle) {
        std::cerr << "Error: failed to compile directory '" << input_dir << "'.\n";
        return 1;
    }

    if (!output_aot.empty()) {
        auto aot = ResourceCompiler::serializeAot(*bundle);
        if (!aot) {
            std::cerr << "Error: failed to serialize AOT bundle.\n";
            return 1;
        }
        std::filesystem::create_directories(std::filesystem::path(output_aot).parent_path());
        std::ofstream ofs(output_aot, std::ios::binary);
        if (!ofs) {
            std::cerr << "Error: cannot open output AOT file: " << output_aot << "\n";
            return 1;
        }
        ofs.write(reinterpret_cast<const char*>(aot->data()), static_cast<std::streamsize>(aot->size()));
        if (!ofs) return 1;
    }

    if (!output_header.empty()) {
        auto hdr = ResourceCompiler::emitEmbeddedCppHeader(*bundle, symbol_name);
        if (!hdr) {
            std::cerr << "Error: failed to emit embedded header.\n";
            return 1;
        }
        std::filesystem::create_directories(std::filesystem::path(output_header).parent_path());
        std::ofstream ofs(output_header, std::ios::binary);
        if (!ofs) {
            std::cerr << "Error: cannot open output header file: " << output_header << "\n";
            return 1;
        }
        ofs << *hdr;
        if (!ofs) return 1;
    }

    std::cout << "gui_resource_compiler OK (bundle=" << bundle->bundle_id
              << ", entries=" << bundle->entries.size() << ")\n";
    return 0;
}
