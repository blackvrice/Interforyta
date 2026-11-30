# P14-16: GXML/GCSS 언어 서버(LSP) UTF-16 위치·확장 스키마·버전형 소스맵 통합 portable 계약

## 1. 목적 및 경계

- **작업 ID:** `P14-16` (원본 `P14-08` `언어 서버/소스맵 통합`의 포터블 LSP·UTF-16·소스맵 통합 분리 계약)
- **범위:**
  - `tools/gxml_language.py` (`Analysis.source_map()`) 및 `tools/gxml_lsp.py` (`graphicsUI/sourceMap` RPC)에 IDE 비의존 버전형 UTF-16 소스맵 조회 계약을 추가하여 VS Code뿐만 아니라 자체 Native IDE/CLI/`LspClientSession`에서 동일한 프로토콜로 토폴로지 해시·소스 SHA-256·노드/규칙/리소스 UTF-16 위치를 조회할 수 있도록 통합.
  - 실제 `gxml_lsp.py` stdio 프로세스 기반의 UTF-16 서로게이트 페어(`😀`)·한글·P12 확장 컨트롤(`Toolbar`, `CodeEditor`, `StatusBar`, `MenuBar`, `NodeGraph`)·버전 증가/오류/복구/stale 버전 무시 및 `gxmlc.py --source-map` `topology_hash` 일치 검증 (`tests/test_p14_16_lsp_sourcemap_integration.py`).
  - 원본 `P14-08`은 실제 IDE 에디터 버퍼 트랜스크립트 및 `P14-07` 통합 수용 기준을 보존한 채 `planned` 상태를 유지하고 `P14-16`을 선행 조건으로 연결.

## 2. 구현 요약

- **`Analysis.source_map()` & `graphicsUI/sourceMap` RPC:**
  - `format: 1`, `schemaVersion`, `topologyHash`, `versions` (`markup`/`style`/`model`), `sources` (`role`/`uri`/`file`/`version`/`sha256`/`bytes`), `nodes`/`rules`/`resources`의 바이트 `span`과 UTF-16 `location`을 반환한다.
  - 컴파일 오류가 발생한 버전에서는 `null`을 반환하고 `textDocument/publishDiagnostics`로 정확한 UTF-16 위치 진단을 발행한다.
- **검증 시나리오 (`tests/test_p14_16_lsp_sourcemap_integration.py`):**
  - `initialize`의 VS Code 호환 `positionEncoding: "utf-16"`, `hoverProvider`, `definitionProvider`, `completionProvider` 확인.
  - `gxmlc.py --compile-ir --source-map`의 `topology_hash`와 `gxml_lsp.py` `graphicsUI/sourceMap`의 `topologyHash` 100% 일치 확인.
  - 서로게이트 페어 이모지(`😀`, UTF-16 2 units) 뒤의 커맨드 심볼에서 정확한 UTF-16 컬럼으로 `textDocument/definition` 및 `textDocument/hover` 해석 확인.
  - `textDocument/completion`에서 P12 확장 컨트롤(`Toolbar`, `CodeEditor`, `MenuBar`, `NodeGraph`, `StatusBar`) 제안 확인.
  - `didChange` v2(오류 속성 `E_PROPERTY`) → v3(수정 복구) → stale v2 무시 및 정상 `shutdown`/`exit`(종료 코드 0) 확인.

## 3. 검증 증거 (2026-11-30)

| 환경 | 명령 / 대상 | 결과 |
| --- | --- | --- |
| Windows MSVC 19.44 Release (`out/p13-02-win`) | `ctest --test-dir out/p13-02-win --output-on-failure -R "^(core_\|gxml_schema_extension_contracts$\|gxml_templates_resources_contracts$\|gxml_incremental_aot_contracts$\|gxml_lsp_sourcemap_contracts$)"` | **59/59 PASS** (`gxml_lsp_sourcemap_contracts` 포함) |
| Linux Docker GCC 13.3.0 (`--network none`) | `ctest -R "^(gxml_lsp_sourcemap_contracts\|gxml_incremental_aot_contracts\|gxml_templates_resources_contracts\|gxml_schema_extension_contracts)$"` | **4/4 PASS** |

## 4. 한계 및 후속 (`P14-08`)

- 본 작업은 실제 `gxml_lsp.py` stdio 서버와 `gxmlc.py` 소스맵 간 포터블 프로토콜·UTF-16·버전 관리 통합 계약에 한정된다.
- 실제 VS Code/Native IDE 에디터 버퍼 트랜스크립트 및 `P14-07` 배포 통합 수용 기준은 `P14-08`에 유지된다.
