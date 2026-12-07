# GraphicsUI 통합 테마·디자인 토큰·GPU 소재 규격 (`P21`~`P24`)

## 1. 설계 원칙

1. **OS 독립 렌더링:** 모든 공식·사용자 테마는 GraphicsUI 자체 GPU 렌더링 시스템과 `Style`/`ResourceDictionary`/`ThemeManager`를 사용한다. WPF, WinUI, Qt, GTK, AppKit의 네이티브 컨트롤에 의존하지 않는다.
2. **디자인 정체성 및 라이선스 준수:** 외부 디자인 시스템에서 영감을 받은 테마(Material, Fluent, Aqua, Adwaita, Breeze 등)는 독립 구현으로 제공하며, 보호된 상표·아이콘·폰트 리소스를 무단 복제하지 않는다.
3. **기능과 표현 분리:** 컨트롤의 상태 머신(`Normal`/`Hover`/`Pressed`/`Focused`/`Disabled`/`Selected`/`Checked`/`Indeterminate`/`Error`/`Warning`/`Success`)과 시각적 표현(Color Palette, Typography, Spacing, Shape, Elevation, Material, Motion)을 분리한다.
4. **런타임 무재시작 전환:** `ThemeManager`는 테마·Variant(Light/Dark/HighContrast)·Accent Color·Density·EffectQuality 변경 시 UI 트리를 재생성하지 않고 변경된 토큰과 리비전만 갱신하며, 기존 `style.hpp`(`ThemeDefinition`) 및 `resources.hpp`(`ThemeSpec`)와 직접 동기화된다.

## 2. 핵심 구성 요소 (`include/graphics-ui/core/theme_engine.hpp`)

- **Design Tokens:**
  - `ThemeColorPalette`: Background, Surface, SurfaceElevated, SurfaceVariant, Primary, OnPrimary, Accent, Border, Divider, TextPrimary, TextSecondary, TextDisabled, FocusRing, Error, Warning, Success
  - `ThemeTypography`: Display / Heading / Body / Caption / Monospace 패밀리·크기·굵기
  - `ThemeSpacing`: Unit, ControlPaddingX/Y, ItemGap, SectionGap, DensityScale (`Compact`/`Standard`/`Comfortable`)
  - `ThemeShape`: RadiusSmall/Medium/Large, BorderWidth, FocusRingWidth, ControlStyleKind(`Flat`/`Elevated`/`Glossy`/`Rounded`/`Translucent`)
  - `ThemeMaterialSpec`: `MaterialKind` (`Solid`, `Gradient`, `AcrylicInspired`, `MicaInspired`, `FrostedGlass`, `AeroGlass`, `LiquidGlassInspired`, `Glossy`, `Metallic`, `Matte`, `Transparent`), BlurRadius, TintOpacity, NoiseOpacity, SpecularHighlight, FallbackColor
  - `ThemeMotionSpec`: ShortMs, MediumMs, LongMs, ReducedMotion
- **Effect Quality & Fallback Policy:**
  - `EffectQuality`: `Disabled`, `Low`, `Medium`, `High`, `Ultra`, `Auto`
  - `Disabled` 또는 저사양 `Low` 환경에서는 고비용 블러/굴절 효과를 자동으로 `FallbackColor` 기반 불투명/단순 그라데이션 소재로 강등하여 가독성을 보장한다.
- **System Adaptive Theme:**
  - `SystemThemeSnapshot` (OS 플랫폼, Desktop Environment, Dark Mode, High Contrast, Reduced Motion, Accent Color, DPI Scale)
  - 자동 선택 규칙: 사용자 명시 테마 최우선 → 고대비 설정 시 `High Contrast Light/Dark` → Windows(`Fluent`/`Graphics Modern`), macOS(`macOS Modern`/`Graphics Modern`), Linux GNOME(`Adwaita`), Linux KDE(`Breeze`), 기타/미감지(`Graphics Modern`).
  - 등록되지 않은 테마가 선택될 경우 자동으로 `Graphics Modern`으로 안전하게 폴백한다.
- **Theme Package Manifest (`ThemePackageManifest`):**
  - 외부 테마 패키지(`manifest.json` + `tokens.gcss` + `colors/` + `controls/` + `templates/` + `materials/` + `LICENSE`)의 버전·호환성·상속·경로 탈출(`..`)·크기 상한을 `validateThemePackageManifest()`로 사전 검증한다.

## 3. 1단계 공식 내장 테마 (`P21-01` 구현 완료)

| 테마 ID | 변형(Variant) | 컨트롤 형태 | 대비 검증 |
| --- | --- | --- | --- |
| `graphics.modern.light` | Light | Rounded + Elevated | WCAG AA 이상 텍스트 대비 |
| `graphics.modern.dark` | Dark | Rounded + Elevated | WCAG AA 이상 텍스트 대비 |
| `graphics.classic.light` | Light | Classic Bevel / Compact | WCAG AA 이상 텍스트 대비 |
| `graphics.classic.dark` | Dark | Classic Bevel / Compact | WCAG AA 이상 텍스트 대비 |
| `graphics.high_contrast.light` | HighContrastLight | High-Border Flat | WCAG AAA(7:1+) 고대비 |
| `graphics.high_contrast.dark` | HighContrastDark | High-Border Flat | WCAG AAA(7:1+) 고대비 |
