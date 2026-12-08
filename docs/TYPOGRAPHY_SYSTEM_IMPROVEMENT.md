# GraphicsUI Typography 및 Text Rendering 시스템 개선 보고서

- 작성일: `2026-12-08`
- 대상: `GraphicsUI::Core` + `GraphicsUI::SdkRenderer` (DirectWrite / PangoFT2 / CoreText) + 표준 컨트롤 + GXML/GCSS

## 1. 근본 원인 분석 (System Monitor 가독성 부족)

기존 GraphicsUI의 텍스트 렌더링 품질이 현대적 GUI 프레임워크 대비 부족했던 3가지 직접 원인을 확인하고 제거했다.

1. **1-bit 계단형(Aliased) 래스터화 고정**: Windows `src/sdk/glyph_atlas.cpp`가 `DWRITE_RENDERING_MODE_ALIASED` + `DWRITE_TEXTURE_ALIASED_1x1`을 고정 사용해 글꼴 안티앨리어싱이 전혀 적용되지 않았다.
2. **글꼴 굵기·스타일·장평 하드코딩**: `DWRITE_FONT_WEIGHT_NORMAL`, `DWRITE_FONT_STYLE_NORMAL`, `DWRITE_FONT_STRETCH_NORMAL`이 고정되어 테마나 컨트롤이 SemiBold/Bold/Italic 등을 지정해도 모두 Regular로 그려졌다.
3. **컨트롤 및 GXML/GCSS 미전달**: `control_templates.cpp`와 `ui_control_runtime.cpp`가 `ThemeTypography` 대신 13px 고정 크기와 빈 스타일로 `DrawText`를 생성했다.

## 2. 구현 완료 범위

### 2.1 공통 Typography API (`include/graphics-ui/core/typography.hpp`, `src/core/typography.cpp`)
- `TextStyle`: `font_family`, `fallback_families`, `weight(100~900)`, `FontStyle(normal/italic/oblique)`, `FontStretch(1~9)`, `letter_spacing`, `word_spacing`, `line_height`, `TextAlignment`, `VerticalAlignment`, `TextWrapping`, `TextTrimming`, `TextDecoration(underline/strikethrough)`, `FontSmoothing(default_grayscale/subpixel_cleartype/aliased)`, `TextDirectionMode(auto/ltr/rtl)`, `tabular_numbers`, `FontFeatureSetting`, `FontVariationAxis`.
- **19종 Typography Design Token** (`TypographyTokenRole`, `TypographyScale`, `defaultTypographyScale()`, `parseTypographyTokenRole()`, `textStyleFromToken()`):
  - `DisplayLarge(48/600)` ~ `Caption(12/400)`, `Code(14/400 tabular)`, `MetricLarge(32/600 tabular)`, `MetricMedium(24/600 tabular)`.
- **OS 독립 스레드 안전 `FontManager`**: 글꼴 페이스 등록/중복 방지, 메모리 TTF/OTF/TTC 바이너리 매직 검증(`detectFontBinaryFormat`), Fallback Chain, Unicode 범위별 우선 글꼴 규칙, 누락 글꼴 진단(`missingFontDiagnostics`).
- **하위 호환성 100% 유지**: `DrawText` 6번째 멤버로 `TextStyle style{};` 추가 (기존 5-필드 aggregate 초기화 유지). `ThemeTypography`에 `fallback_families`, `token_scale`, `resolveToken()` 추가.

### 2.2 플랫폼별 텍스트 엔진 및 GlyphAtlas 개선
- **Windows DirectWrite (`src/sdk/glyph_atlas.cpp`)**:
  - 기본 `FontSmoothing::default_grayscale`에 `DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC` + `DWRITE_TEXTURE_CLEARTYPE_3x1` 평균화 8-bit Grayscale AA 적용 (임의 투명 GPU 타깃 안전). 레거시 픽셀 테스트 호환을 위해 `FontSmoothing::aliased` 유지.
  - Weight(100~900), Style(Normal/Italic/Oblique), Stretch(1~9), FontFamily + Fallback 체인 캐시, Alignment/VerticalAlignment, Wrapping, Trimming(Ellipsis), LineHeight, LetterSpacing(`IDWriteTextLayout1`), RTL/LTR, OpenType `tnum` 및 사용자 정의 Feature 적용.
  - `DrawUnderline` / `DrawStrikethrough`: 아틀라스 16×16 불투명 흰 타일을 활용한 완전 실선 렌더링.
  - GlyphAtlas 페이지 크기 256→512(`page_limit=32`) 확장 및 한도 도달 시 안전 eviction 복구.
- **Linux PangoFT2 (`src/sdk/glyph_atlas_linux.cpp`)**: Family+Fallback 체인, PangoWeight/Style/Stretch, Alignment, Wrapping, Ellipsize, LetterSpacing, `tnum=1` 적용 (물리 Linux 실기 검증은 장비 확보 후 별도 진행).
- **macOS CoreText (`src/sdk/glyph_atlas_macos.mm`)**: 안정 복합 캐시 키(PostScript name, weight, style, glyph_id, scaled px), `kCTFontWeightTrait`, `kCTFontSymbolicTrait`, `kCTKernAttributeName` 적용 (물리 macOS 실기 검증은 장비 확보 후 별도 진행).

### 2.3 표준 컨트롤 및 GXML/GCSS 통합
- `control_templates.cpp` / `ui_control_runtime.cpp`: 컨트롤 역할별 기본 토큰(버튼/메뉴/탭 `label_large` 14px/500, 카드/다이얼로그 `title_medium` 16px/600, 본문 `body_medium` 14px/400) 자동 적용 및 `UiElementSpec::typography_token` / `text_style` / `font_size` 오버라이드 + `setProperty("typography"|"font_family"|"font_size"|"font_weight"|"font_style")` 지원.
- `gxml_advanced.hpp` / `gxml_advanced.cpp`: GCSS `font-style`, `font-stretch`, `line-height`, `letter-spacing`, `font-variant-numeric: tabular-nums`, `text-align`, `text-decoration`, `typography` 파싱, 상속, AOT 바이너리 직렬화/역직렬화 왕복 지원.

### 2.4 System Monitor 권장 타이포그래피 계층 적용 예시
```css
.app-title    { typography: HeadlineSmall; } /* 20px / 600 */
.panel-header { typography: TitleMedium; }   /* 16px / 600 */
.metric-value { typography: MetricLarge; }   /* 32px / 600 / tabular-nums */
.action-btn   { typography: LabelLarge; }    /* 14px / 500 */
.body-text    { typography: BodyMedium; }    /* 14px / 400 */
.sub-caption  { typography: Caption; }       /* 12px / 400 */
```

## 3. 실기 검증 결과 (2026-12-08, Windows MSVC 19.44 / GraphicsSDK `681f0b33`)

- **CTest 7/7 PASS**: `core_typography_contracts`, `core_gxml_advanced_contracts`, `core_ui_control_runtime_contracts`, `sdk_typography_showcase_warp`, `sdk_ui_controls_integration_warp`, `sdk_p35_render_policy_idle_warp`, `sdk_p35_theme_3way_benchmark_warp`.
- **독립 GPU 검증 앱 (`gui_sdk_typography_showcase.exe --verify`)**:
  - **물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`, D3D12)**: [gtx1660s_verify.json](../benchmarks/results/typography/2026-12-08/gtx1660s_verify.json)
    - Weight 400 vs 700: `1,507 px` → `2,065 px` (+37.0% 굵기 증가 픽셀 검증)
    - 8-bit Grayscale AA 중간 밝기 픽셀: `1,403 px` (vs Aliased 구별 확인)
    - Italic 구별: `true`
    - Underline: `1,688 px` (+181px 실선), Strikethrough: `1,612 px` (+105px 실선)
    - 누락 글꼴 Fallback + 다국어(한/영/일/중): `2,291 px` 정상 렌더링
    - DPI 1.0x / 1.5x / 2.0x 픽셀: `[570, 1093, 1769]` 비례 증가
    - 1280×720 풀 쇼케이스 대시보드 (warmup 3 + 20프레임): **P50 `7.244 ms` / P95 `8.235 ms`**, 아틀라스 `1`페이지, 캐시 글리프 `612`개, 히트 `27,597`회 (97.8% 히트율), `active_surfaces = 0`.
  - **WARP (`Microsoft Basic Render Driver`, `validation=true`)**: [warp_validation_verify.json](../benchmarks/results/typography/2026-12-08/warp_validation_verify.json)
    - 물리 GPU와 픽셀 단위 결과 일치, Validation 오류 0, P50 `25.757 ms` / P95 `28.607 ms`.
- **Public API 감사**: `py tools/audit_public_api.py --check` PASS (`headers=68, symbols=681, violations=0`).

## 4. 미검증 경계
- Linux(PangoFT2) 및 macOS(CoreText) 실기 GPU/데스크톱 픽셀 검증은 해당 물리 장비 확보 후 별도 수행한다.
