#pragma once

#include <graphics-ui/core/core.hpp>
#include <graphics-ui/core/render.hpp>
#include <graphics-ui/core/state_store.hpp>
#include <graphics-ui/core/theme_engine.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace graphics_ui::core {

// GXML 데이터 바인딩 방향 모드다.
enum class BindingMode : std::uint8_t {
    one_way = 0,
    two_way = 1,
    one_time = 2,
    one_way_to_source = 3,
};

// GCSS 확장 의사 클래스 상태다.
enum class GcssPseudoState : std::uint8_t {
    none = 0,
    hover = 1,
    active = 2,
    focus = 3,
    disabled = 4,
    checked = 5,
    selected = 6,
    first_child = 7,
    last_child = 8,
};

// GCSS 선택자 명시도 (inline, id, class/pseudo, type) 튜플이다.
struct GcssSpecificity {
    std::uint16_t inline_weight{0};
    std::uint16_t id_weight{0};
    std::uint16_t class_weight{0};
    std::uint16_t type_weight{0};

    auto operator<=>(const GcssSpecificity&) const = default;
};

// GXML 양방향 바인딩용 값 변환기(ValueConverter)다.
struct GxmlValueConverter {
    std::string id;
    std::function<Result<StateValue>(const StateValue&)> to_ui;
    std::function<Result<StateValue>(const StateValue&)> from_ui;
};

// GXML 입력 검증 규칙(ValidationRule)이다.
struct GxmlValidationRule {
    std::string id;
    std::function<Result<void>(const StateValue&)> validate;
    std::string message;
};

// GXML 바인딩 정의다.
struct GxmlBindingSpec {
    std::string node_id;
    std::string field_name;
    BindingMode mode{BindingMode::one_way};
    std::string converter_id;
    std::string validator_id;
};

// GXML 조건부(g:if)·반복(g:for)·동적 테마 리소스(theme:*) 계층 템플릿 요소다.
struct GxmlTemplateNode {
    std::string id;
    std::string tag;
    std::string class_name;
    std::string condition_expr;
    std::string repeat_source;
    std::string theme_resource_ref;
    std::string text_template;
    std::optional<std::uint32_t> parent_index;
    std::string namespace_prefix;
    std::unordered_map<std::string, std::string> attributes;
    bool is_content_property{false};
    bool operator==(const GxmlTemplateNode&) const = default;
};

// 런타임 평가 완료된 GXML 계층 요소 인스턴스다.
struct GxmlEvaluatedNode {
    std::string id;
    std::string tag;
    std::string class_name;
    std::string resolved_text;
    std::optional<RenderColor> resolved_theme_color;
    std::string parent_id;
    std::unordered_map<std::string, std::string> attributes;
    bool operator==(const GxmlEvaluatedNode&) const = default;
};

// GCSS Keyframe 단계 값이다.
struct GcssKeyframeStep {
    double offset{0.0};
    double opacity{1.0};
    double translate_x{0.0};
    double translate_y{0.0};
    double scale{1.0};
    bool operator==(const GcssKeyframeStep&) const = default;
};

// GCSS @keyframes 애니메이션 정의다.
struct GcssKeyframes {
    std::string name;
    std::vector<GcssKeyframeStep> steps;
    bool operator==(const GcssKeyframes&) const = default;
};

// GCSS 확장 규칙(Pseudo, Specificity, Material Reference 포함)이다.
struct GcssAdvancedRule {
    std::string tag;
    std::string id;
    std::string class_name;
    GcssPseudoState pseudo{GcssPseudoState::none};
    GcssSpecificity specificity{};
    std::uint32_t source_order{0};
    std::optional<RenderColor> color;
    std::optional<RenderColor> background;
    std::optional<double> opacity;
    std::optional<MaterialKind> material_ref;
    std::string animation_name;
    bool operator==(const GcssAdvancedRule&) const = default;
};

// GCSS 규칙 적용 결과 스타일이다.
struct GcssResolvedStyle {
    RenderColor color{255, 255, 255, 255};
    RenderColor background{0, 0, 0, 0};
    double opacity{1.0};
    MaterialKind material{MaterialKind::solid};
    std::string animation_name;
    bool operator==(const GcssResolvedStyle&) const = default;
};

// 사전 컴파일(AOT) 및 런타임 공용 GXML/GCSS 패키지다.
struct CompiledGxmlPackage {
    std::uint32_t version{1};
    std::vector<GxmlTemplateNode> nodes;
    std::vector<GcssAdvancedRule> rules;
    std::vector<GcssKeyframes> keyframes;
    std::unordered_map<std::string, std::string> namespaces;
    std::vector<std::string> imports;
    std::unordered_map<std::string, std::vector<GxmlTemplateNode>> user_controls;
    bool operator==(const CompiledGxmlPackage&) const = default;
};

// GXML Two-Way Binding, ValueConverter, Validation 엔진이다.
class GxmlBindingEngine {
public:
    [[nodiscard]] Result<void> registerConverter(GxmlValueConverter converter);
    [[nodiscard]] Result<void> registerValidator(GxmlValidationRule rule);
    [[nodiscard]] Result<void> bind(GxmlBindingSpec spec);

    [[nodiscard]] Result<StateValue> pullToUi(std::string_view node_id, const StateValue& model_value) const;
    [[nodiscard]] Result<StateValue> pushFromUi(std::string_view node_id, const StateValue& ui_value);
    [[nodiscard]] std::string lastValidationError(std::string_view node_id) const;

private:
    std::unordered_map<std::string, GxmlValueConverter> converters_;
    std::unordered_map<std::string, GxmlValidationRule> validators_;
    std::unordered_map<std::string, GxmlBindingSpec> bindings_;
    std::unordered_map<std::string, StateValue> last_valid_;
    std::unordered_map<std::string, std::string> last_errors_;
};

// GXML/GCSS 확장 텍스트를 파싱해 CompiledGxmlPackage를 생성한다.
[[nodiscard]] Result<CompiledGxmlPackage> parseGxmlGcssRuntime(std::string_view gxml_text, std::string_view gcss_text);

// GXML/GCSS 텍스트를 바이너리 AOT 포맷(GUIA v1 + FNV-1a 체크섬)으로 사전 컴파일한다.
[[nodiscard]] Result<std::vector<std::byte>> compileGxmlGcssToAot(std::string_view gxml_text, std::string_view gcss_text);

// 바이너리 AOT 데이터에서 텍스트 파싱 없이 CompiledGxmlPackage를 즉시 복원한다.
[[nodiscard]] Result<CompiledGxmlPackage> loadGxmlGcssFromAot(std::span<const std::byte> aot_bytes);

// 조건부(g:if)·반복(g:for)·동적 테마 리소스(theme:*)를 런타임 상태와 테마로 평가한다.
[[nodiscard]] Result<std::vector<GxmlEvaluatedNode>> evaluateGxmlTemplates(
    const CompiledGxmlPackage& pkg,
    const std::unordered_map<std::string, bool>& bool_flags,
    const std::unordered_map<std::string, std::vector<std::string>>& repeat_lists,
    const ThemeProfile& theme);

// Specificity 및 Pseudo-Class 규칙으로 노드의 최종 스타일을 계산한다.
[[nodiscard]] GcssResolvedStyle resolveGcssStyle(
    const CompiledGxmlPackage& pkg,
    std::string_view tag,
    std::string_view id,
    std::string_view class_name,
    GcssPseudoState pseudo,
    const ThemeProfile& theme);

// @keyframes 애니메이션의 [0, 1] 진행 시점 보간 상태를 계산한다.
[[nodiscard]] Result<GcssKeyframeStep> sampleGcssKeyframes(
    const CompiledGxmlPackage& pkg,
    std::string_view animation_name,
    double progress);

// 버전형 트랜잭션 Hot Reload 컨트롤러(실패 시 직전 정상 패키지 보존)다.
class GxmlHotReloadController {
public:
    [[nodiscard]] Result<void> applySource(std::uint64_t version, std::string_view gxml_text, std::string_view gcss_text);
    [[nodiscard]] Result<void> applyAot(std::uint64_t version, std::span<const std::byte> aot_bytes);
    [[nodiscard]] std::uint64_t currentVersion() const noexcept { return version_; }
    [[nodiscard]] const CompiledGxmlPackage& activePackage() const noexcept { return active_; }

private:
    std::uint64_t version_{0};
    CompiledGxmlPackage active_{};
};

} // namespace graphics_ui::core
