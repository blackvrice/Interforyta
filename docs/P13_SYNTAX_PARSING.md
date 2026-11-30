# P13-05 — 구문 파싱 후보 비교 및 언어 중립 색상 스팬

## 비교 후보 및 라이선스

| 후보 | 구현·버전 | 라이선스 | Core 의존성 |
|---|---|---|---|
| **직접 증분 Lexical (`direct_lexical`)** | `GraphicsUI::Core` `SyntaxHighlighter` ([syntax.hpp](../include/graphics-ui/core/syntax.hpp), [syntax.cpp](../src/core/syntax.cpp)) | **MIT** (GraphicsUI 자체 소스) | 외부 의존성 **없음** |
| **Tree-sitter (`tree_sitter`)** | `tree-sitter v0.25.9` (`a467ea85`), `tree-sitter-cpp v0.23.4` (`f41e1a04`), `tree-sitter-xml v0.7.0` (`4b64dd3a`), `tree-sitter-css v0.23.2` (`c0d581e3`) | **MIT** (각 upstream `LICENSE` 보존, `.deps/tree-sitter/` 격리) | 선택형 `GUI_BUILD_SYNTAX_STUDY=ON` 연구 전용 (기본 OFF) |

## 구현된 Core 구문 강조 계약

- **언어 중립 스팬:** `SyntaxTokenKind` 14종(`plain`, `comment`, `string_literal`, `number_literal`, `keyword`, `type_name`, `identifier`, `property_name`, `tag_name`, `attribute_name`, `operator_token`, `punctuation`, `preprocessor`, `error`)과 행 상대 UTF-8 바이트 반열림 구간 `SyntaxSpan{begin, end, kind}`.
- **증분 Dirty Line 상태 머신:** 행 종료 `LexerState`(C++ 블록 주석/raw 문자열/전처리기 줄 연속, GXML 주석/CDATA/태그/바인딩, GCSS 블록 주석/선언 블록)를 행마다 저장한다. `applyEdit(doc, edit)`은 변경된 행부터 재렉싱하고, 변경 영역 경계 이후 상태가 기존 상태와 일치하면 즉시 수렴 종료한다. 행 상대 오프셋을 사용하므로 앞선 행 편집 시 뒷 행 오프셋 이동 비용이 없다.
- **Stale Revision 거부:** `lineSpans(expected_revision, line)`, `rangeSpans(...)`, `applyEdit(doc, edit)`, `validateSyntaxLineSpans(doc_or_snap, spans)` 모두 문서 개정 불일치 시 `ErrorCode::stale_handle`을 반환한다.
- **오류 복구 및 메모리 계측:** 닫히지 않은 문자열/주석/태그/단독 `*/`를 `SyntaxTokenKind::error`로 안전하게 표시하며, 모든 내부 버퍼를 PMR `memory_resource`로 계측한다.

## 동일 코퍼스 벤치마크 결과 (2026-11-30)

동일한 C++(121,780 B), GXML(107,850 B), GCSS(60,980 B) 코퍼스에서 초기 전체 파싱(15회), 중앙 단일 행 국소 편집(64회), 블록 주석 열기/닫기 토글(32회), 비정상 입력 오류 복구, 할당기 기준 정적/최대/종료 메모리(PMR vs `ts_set_allocator`)를 측정했다.

### Windows 11 MSVC 19.44 Release (`/O2`)

| 언어 | 후보 | Full P95 (µs) | Local Edit P95 (µs) | Comment Toggle P95 (µs) | Steady (KiB) | Peak (KiB) | 종료 live | 오류 복구 |
|---|---|---:|---:|---:|---:|---:|---:|---|
| C++ | **direct_lexical** | **1,225.00** | **0.20** | **0.50** | **843.8** | 1,687.7 | 0 | pass |
| C++ | tree_sitter | 12,032.70 | 309.90 | 309.80 | 2,578.6 | 2,623.2 | 0 | pass |
| GXML | **direct_lexical** | **663.20** | **0.20** | **0.10** | **603.2** | 1,206.4 | 0 | pass |
| GXML | tree_sitter | 33,196.30 | 8,947.00 | 9,002.00 | 5,745.2 | 6,212.0 | 0 | pass |
| GCSS | **direct_lexical** | **501.80** | **0.20** | **0.10** | **421.9** | 843.9 | 0 | pass |
| GCSS | tree_sitter | 9,382.80 | 815.10 | 4,347.20 | 897.0 | 1,253.5 | 0 | pass |

### Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`)

| 언어 | 후보 | Full P95 (µs) | Local Edit P95 (µs) | Comment Toggle P95 (µs) | Steady (KiB) | Peak (KiB) | 종료 live | 오류 복구 |
|---|---|---:|---:|---:|---:|---:|---:|---|
| C++ | **direct_lexical** | **1,161.79** | **0.07** | **0.51** | **881.3** | 1,762.6 | 0 | pass |
| C++ | tree_sitter | 7,015.19 | 151.62 | 149.09 | 2,578.6 | 2,623.2 | 0 | pass |
| GXML | **direct_lexical** | **300.20** | **0.08** | **0.08** | **800.1** | 1,600.2 | 0 | pass |
| GXML | tree_sitter | 17,753.78 | 5,414.26 | 5,335.40 | 5,745.2 | 6,212.0 | 0 | pass |
| GCSS | **direct_lexical** | **292.64** | **0.09** | **0.09** | **440.7** | 881.4 | 0 | pass |
| GCSS | tree_sitter | 2,900.25 | 294.97 | 1,072.64 | 897.0 | 1,253.5 | 0 | pass |

## 채택 판정

- **Core 기본 구문 강조 엔진으로 `direct_lexical` (`SyntaxHighlighter`) 채택 (MIT, 외부 의존성 0).**
  - 양 플랫폼 모든 언어에서 초기 파싱 **6~59배**, 국소 증분 편집 **1,500배 이상** 빠르며 정적 메모리 사용량도 **2.1~9.5배** 적다.
  - GXML 바인딩(`{state.field}`) 및 GCSS `@theme` 등 자체 확장 문법을 별도 C 문법 생성 파이프라인 없이 직접 지원한다.
  - Tree-sitter는 전체 CST/AST가 필요한 고수준 구조 질의가 필요해질 경우 선택형 확장으로만 고려하며, 기본 `GraphicsUI::Core`에는 포함하지 않는다.

## 검증 및 증거

- Windows MSVC 19.44 Release: Core CTest **36/36 PASS** (`core_syntax_contracts` 포함, C++/GXML/GCSS 각 250회 랜덤 증분·전체 등가성 퍼징, stale revision 거부, 오류 복구, PMR 누수 0), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- Linux GCC 13.3 Docker Release (`-O2`): `core_text_contracts` / `core_text_document_contracts` / `core_syntax_contracts` **3/3 PASS**, 설치 `core_consumer` **1/1 PASS**.
- Linux GCC 13.3 Docker ASan+UBSan+LSan (`-O1 -g`): **3/3 PASS** (메모리 오류·UB·누수 0).
- 원자료:
  - [Windows 벤치마크 JSON](../benchmarks/results/phase13/2026-11-30/syntax-parsing-comparison-01/windows-benchmark.json)
  - [Linux 벤치마크 JSON](../benchmarks/results/phase13/2026-11-30/syntax-parsing-comparison-01/linux-benchmark.json)
