# GraphicsUI 공식 테마 전수 조사 및 테마 ID 정본 (P29-00)

> 기준일: 2026-12-07 · 기계 정본: [THEME_ID_REGISTRY.json](THEME_ID_REGISTRY.json) · 감사 도구: [audit_theme_registry.py](../tools/audit_theme_registry.py)

## 1. 전수 조사 요약

| 분류 | 출처 | 개수 | 비고 |
| --- | --- | ---: | --- |
| Stage 1 (기본 내장) | `src/core/theme_engine.cpp` | 6 | `ThemeManager::create()` 시 기본 등록 (최소 안전 폴백 포함) |
| Stage 2 (핵심 디자인 시스템) | `src/core/official_themes.cpp` | 10 | Material 3 / Fluent 2 / macOS Modern / Adwaita / Breeze |
| Stage 3 (GPU 소재·추가 OS) | `src/core/official_themes.cpp` | 10 | Aero / Aqua / macOS Glass / Metro / GTK Classic / Qt Fusion |
| Stage 4 (인기·전문·접근성/경량) | `src/core/official_themes.cpp` | 24 | Carbon / Ant / Bootstrap / Primer / Shadcn / Nord / Catppuccin / Dracula / 전문 앱 7 / 접근성·경량 3 |
| **정적 등록 합계** | — | **50** | 중복 ID **0건** |
| 동적 팩토리 테마 | `makeMaterial3DynamicTheme()` | **2** | `material3.dynamic.light`, `material3.dynamic.dark` |
| **총 정본 테마 ID** | — | **52** | `P29-06 ~ P29-12` 전환 그룹 A~G 100% 매핑 |

## 2. P29 전환 그룹(A~G) 매핑 매트릭스

| 그룹 | 작업 ID | 대상 정본 테마 ID | 개수 |
| --- | --- | --- | ---: |
| **그룹 A** (Graphics UI 자체 & High Contrast) | `P29-06` | `graphics.modern.dark`, `graphics.modern.light`, `graphics.classic.light`, `graphics.classic.dark`, `graphics.high_contrast.dark`, `graphics.high_contrast.light` | 6 |
| **그룹 B** (Google Material 2/3/Dynamic) | `P29-07` | `material3.light`, `material3.dark`, `material2.light`, `material2.dark`, `material3.dynamic.light`, `material3.dynamic.dark` | 6 |
| **그룹 C** (Windows Fluent 2/Aero/Metro) | `P29-08` | `fluent2.light`, `fluent2.dark`, `aero.glass`, `aero.basic`, `metro.light`, `metro.dark` | 6 |
| **그룹 D** (macOS Modern/Aqua/Glass) | `P29-09` | `macos.modern.light`, `macos.modern.dark`, `aqua.classic`, `aqua.brushed_metal`, `macos.glass.light`, `macos.glass.dark` | 6 |
| **그룹 E** (Linux Adwaita/Breeze/GTK/Qt) | `P29-10` | `adwaita.light`, `adwaita.dark`, `breeze.light`, `breeze.dark`, `gtk.classic`, `qt.fusion` | 6 |
| **그룹 F** (인기 디자인 시스템) | `P29-11` | `carbon.light`, `carbon.dark`, `ant_design.light`, `ant_design.dark`, `bootstrap.light`, `primer.light`, `primer.dark`, `shadcn.light`, `shadcn.dark`, `nord.dark`, `catppuccin.mocha`, `dracula.dark` | 12 |
| **그룹 G** (전문 앱 & 접근성/경량) | `P29-12` | `professional.light`, `professional.dark`, `visual_studio.dark`, `jetbrains.dark`, `game_editor.dark`, `industrial.control`, `data_analytics.light`, `accessibility.large_text`, `accessibility.reduced_motion`, `performance.low_resource` | 10 |

## 3. Variant Overlay 및 별칭(Alias) 정책

- **신규 Variant Overlay (P29-06~P29-13에서 GCSS 오버레이로 추가):**
  - `material3.compact`, `fluent2.compact`, `graphics.minimal.light`, `graphics.minimal.dark`, `graphics.high_contrast.custom`, `system.adaptive`
- **별칭(Alias) 정본 매핑:**
  - `dark` → `graphics.modern.dark`
  - `light` → `graphics.modern.light`
  - `dracula` → `dracula.dark`
  - `nord` → `nord.dark`
  - `industrial.dark` → `industrial.control`

## 4. 검증 명령

```sh
python tools/audit_theme_registry.py --check
python tests/test_p29_theme_id_registry.py
```
