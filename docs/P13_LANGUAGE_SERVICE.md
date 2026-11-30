# P13-07 — LSP / clangd vs 자체 언어 서비스 비교 및 Core LSP 클라이언트

## 구현 범위

OS·프로세스·소켓 의존성이 없는 `GraphicsUI::Core` 계층의 버전형 LSP 클라이언트 상태 머신과 실제 서버 비교 드라이버를 구현했다.

- 공개 헤더: [language_service.hpp](../include/graphics-ui/core/language_service.hpp)
- 구현: [language_service.cpp](../src/core/language_service.cpp)
- Core 계약·가짜 LSP 트랜스크립트 테스트: [core_language_service_tests.cpp](../tests/core_language_service_tests.cpp)
- 실기 GXML LSP / `clangd` / 자체 인덱서 비교 드라이버 및 테스트: [lsp_comparison.py](../tools/lsp_comparison.py), [test_p13_07_lsp_comparison.py](../tests/test_p13_07_lsp_comparison.py)
- 설치 Core 소비자 검증: [core-consumer/main.cpp](../tests/core-consumer/main.cpp)

## Core 프로토콜 및 버전 계약

1. **UTF-8 ↔ LSP UTF-16 위치 변환:** `utf8ByteToLspPosition()` / `lspPositionToUtf8Byte()`가 BMP(한글 등 3B UTF-8 → 1 UTF-16 단위)와 보충 평면 서로게이트 페어(이모지 4B UTF-8 → 2 UTF-16 단위), 행 끝 클램프 및 서로게이트 중간 스냅을 처리한다.
2. **엄격한 프레이밍:** `encodeLspFrame()` / `LspFrameDecoder`는 `Content-Length` 필수, 헤더 16줄 제한, 최대 16 MiB 프레임 제한, 1바이트 단위 스트리밍 분할 재조립을 검증한다.
3. **Stale 응답 무시 및 자동 취소:**
   - `requestCompletion()` / `requestHover()` / `requestDefinition()`은 `expected_revision`이 열린 문서 개정과 다르면 즉시 `ErrorCode::stale_handle`을 반환한다.
   - `changeDocument()`는 해당 문서의 이전 개정 미완료 요청들에 대해 `$/cancelRequest` 알림을 자동 송신한다.
   - `feedIncoming()`은 취소된 요청의 지연 응답(`cancelled_replies_ignored`)과 이전 개정 응답/진단(`stale_replies_ignored`, `stale_diagnostics_ignored`)을 폐기하고 현재 개정 이벤트만 전달한다.
   - `validateDiagnostics()` / `validateCompletion()` / `validateNavigation()`도 문서 개정 불일치 시 `ErrorCode::stale_handle`을 반환한다.

## 실기 서버 비교 결과 (2026-11-30, Windows 11)

동일한 멀티파일 C++23 프로젝트(`widget_math.hpp` + `main.cpp` + `compile_commands.json`) 및 GXML 문서에서 실제 서버를 구동해 측정했다([원자료 JSON](../benchmarks/results/phase13/2026-11-30/lsp-language-service-01/comparison.json)).

| 대상 | 초기화 | 정의 이동 | 자동완성 | 호버 | 의미적 타입 오류 진단 | `$/cancelRequest` | 종료 코드 |
|---|---:|---:|---:|---:|---|---|---:|
| **기존 GXML/GCSS LSP** (`tools/gxml_lsp.py`) | 201.95 ms | 지원 (P8-07) | 3.02 ms (11항목) | 0.24 ms | **pass** (스키마 오류 검출) | 지원 | 0 |
| **실제 `clangd 23.0.0git`** (Windows) | 150.18 ms | **215.71 ms** (크로스 파일 `widget_math.hpp` 이동) | **65.00 ms** (`totalScore` 등 멤버 3항목) | **11.24 ms** | **pass** (인자 타입 불일치 검출) | **pass** | 0 |
| **자체 경량 C++ 인덱서** (정규식/어휘 기준선) | 1.11 ms | 0.001 ms (얕은 선언명 매칭만) | 미지원 | 미지원 | **fail** (템플릿·오버로드·매크로·타입 검사 불가) | 해당 없음 | 0 |

## 아키텍처 채택 결정

1. **GXML / GCSS → 기존 자체 GXML/GCSS LSP (`tools/gxml_lsp.py`) 유지 및 Core `LspClientSession` 연동**
   - GraphicsUI 고유 스키마, `.guir` IR, Designer 패치(`graphicsUI/designPatch`)를 네이티브로 소유하며 지연 시간이 0.2~3 ms대로 충분히 빠르다.
2. **C++ → 외부 `clangd` 프로세스 over 표준 LSP (`LspClientSession`) 채택**
   - C++23 템플릿·오버로드 해석·매크로 전개·크로스 헤더 정의 이동·정확한 의미 진단을 자체 파서로 재구현하는 유지보수 비용이 비현실적이며, 실제 `clangd`는 초기화 150 ms·자동완성 65 ms·호버 11 ms로 실용 범위 내에 있다.
   - `clangd`는 외부 프로세스(Apache-2.0 with LLVM-exception)로만 통신하며 `GraphicsUI::Core`에 링크·포함하지 않는다.
   - `clangd` 미설치 또는 워밍업 중에는 `P13-05`의 `SyntaxHighlighter`(0.2 µs 국소 증분 강조)가 즉각적인 로컬 구문 강조를 담당한다.

## 검증 요약

- **Windows 11 MSVC 19.44 Release (`/W4 /permissive-`):** `core_*` 37/37 + `language_service_comparison_contracts` 1/1 (총 **38/38 PASS**, 실제 `clangd 23.0.0git` + `gxml_lsp.py` 포함), `--install --component Core` + `tests/core-consumer` **1/1 PASS**.
- **Linux Ubuntu 24.04 Docker GCC 13.3 Release (`-O2`):** `core_text_contracts` / `core_text_document_contracts` / `core_syntax_contracts` / `core_language_service_contracts` / `language_service_comparison_contracts` **5/5 PASS** (컨테이너 내 `clangd` 미설치로 `clangd` 항목은 명시적 skip, GXML LSP 실기 통과), 설치 `core_consumer` **1/1 PASS**.
- **Linux GCC 13.3 ASan+UBSan+LSan (`-O1 -g`):** `core_*` **4/4 PASS** (메모리 오류·UB·누수 0).
