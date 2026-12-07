#pragma once

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/gxml_advanced.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace graphics_ui::core {

// GXML/GCSS 진단 심각도다.
enum class GxmlDiagnosticSeverity : std::uint8_t {
    info = 0,
    warning = 1,
    error = 2,
};

// Compiler/Designer/LSP가 단일 공유하는 GXML/GCSS 진단 항목이다.
struct GxmlDiagnostic {
    std::string file_path;
    std::uint32_t line{1};
    std::uint32_t column{1};
    std::string code;
    GxmlDiagnosticSeverity severity{GxmlDiagnosticSeverity::error};
    std::string message;
    std::vector<std::string> fix_suggestions;
    bool operator==(const GxmlDiagnostic&) const = default;
};

// GXML/GCSS 통합 진단 분석 결과다.
struct GxmlDiagnosticReport {
    std::optional<CompiledGxmlPackage> package;
    std::vector<GxmlDiagnostic> diagnostics;

    [[nodiscard]] bool hasErrors() const noexcept;
    [[nodiscard]] std::size_t errorCount() const noexcept;
    [[nodiscard]] std::size_t warningCount() const noexcept;
    [[nodiscard]] std::string toCompilerText() const;
    [[nodiscard]] std::string toLspDiagnosticsJson() const;
};

// GXML/GCSS 소스를 분석해 파일·행·열·코드·심각도·수정 후보를 포함한 통합 진단 리포트를 생성한다.
[[nodiscard]] GxmlDiagnosticReport analyzeGxmlGcssWithDiagnostics(
    std::string_view gxml_path,
    std::string_view gxml_text,
    std::string_view gcss_path,
    std::string_view gcss_text);

// Compiler/Designer/LSP가 단일 원본으로 공유하는 GXML/GCSS 언어 메타데이터다.
class GxmlToolingMetadata {
public:
    [[nodiscard]] static const std::vector<std::string>& standardControlTags();
    [[nodiscard]] static const std::vector<std::string>& standardGcssProperties();
    [[nodiscard]] static const std::vector<std::string>& standardPseudoClasses();
    [[nodiscard]] static const std::vector<std::string>& standardThemeTokens();
    [[nodiscard]] static std::string exportMetadataJson();
};

} // namespace graphics_ui::core
