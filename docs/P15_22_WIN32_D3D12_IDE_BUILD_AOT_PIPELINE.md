# P15-22 Windows Native IDE 실제 CMake Presets · AOT(`gxmlc.py`) · Debug/Release 빌드·실행·취소 파이프라인 보고서

## 1. 작업 범위 및 `P15-05`과의 경계
- **`P15-22` (완료 — Windows Win32+D3D12 범위):** `P15-05`("Build configuration/CMake/AOT/run")의 Windows Native IDE 실제 외부 프로세스(`cmake`, `tools/gxmlc.py`, MSVC 빌드 산출물 실행 및 취소) 통합과 D3D12 Output/Error List 렌더링 검증을 독립 ID로 분리 완료했다.
- **`P15-05` (미진행 유지):** 다중 OS 공통 워크스페이스/증분 AOT(`P15-02`/`P14-07`) 선행 요건은 우회하지 않고 `planned` 상태로 보존한다.

## 2. 구현 내용 ([examples/ide/main.cpp](../examples/ide/main.cpp), [CMakeLists.txt](../CMakeLists.txt))
- **`loadCMakePresetsFromDisk()`:** 디스크 `CMakePresets.json`에서 `configurePresets`를 파싱해 `BuildPipelineModel::loadPresets()`로 로드하며, 열기 시 자동 실행하지 않음(`idle`, `runCount == 0`)을 보장한다.
- **`runAotCompile()`:** 실제 `py tools/gxmlc.py --compile-ir --markup ... --style ... --output ... --source-map ...` 실행(`BuildStage::aot_compile`)으로 `.guir` 및 `.sourcemap.json`을 생성한다.
- **`runPipelineCommand()`:** 실제 `cmake --preset`, `cmake --build --config Debug|Release`, 빌드된 샘플 실행 파일(`sample_app.exe`)을 순차 실행하고 stdout/stderr를 `BuildPipelineModel::appendOutput()`에 공급해 구조화 진단과 소스맵 역매핑을 수행한다.
- **`runCancellableCommand()`:** 실제 실행 중인 Win32 프로세스(`CreateProcessA`)에 `BuildPipelineModel::requestCancel()` → `TerminateProcess()` → `BuildRunState::cancelled` 전환을 수행한다.
- **Output / Error List 패널 (`BottomPanelTab::output`):** 구조화된 오류/경고와 역매핑된 원본 파일(`ui/panel.gxml:1 (mapped)`)을 D3D12로 실시간 표시한다.

## 3. 실제 검증 결과 (`gui_sdk_ide.exe --verify-build-pipeline`)

| 검증 항목 | 환경 / 조건 | 결과 | 핵심 수치 |
|---|---|---|---|
| `sdk_ide_build_aot_pipeline_warp` (CTest) | Windows D3D12 WARP (`validation=true`) + 실제 VS 2022 CMake/MSVC + `gxmlc.py` | **PASS** | `presets=2`, `runs=8`, `aot_ir_bytes=348`, `mapped_error=ui/panel.gxml:1`, `cancelled=true` |
| `gui_sdk_ide.exe --verify-build-pipeline` | Windows 물리 GPU (`NVIDIA GeForce GTX 1660 SUPER`) + 실제 VS 2022 CMake/MSVC + `gxmlc.py` | **PASS** | `presets=2`, `runs=8`, Debug/Release 샘플 실행 `"HELLO_IDE_BUILD_RUN_OK"` 확인, `aot_ir_bytes=348`, `mapped_error=ui/panel.gxml:1`, `cancelled=true` |
| `sdk_ide_mvp_warp` (CTest 회귀) | Windows D3D12 WARP (`validation=true`) | **PASS** | 기존 IDE + LSP + Designer Split 회귀 0 |
| `py tools/audit_public_api.py --check` | 공개 Core API 경계 감사 | **PASS** | `41 headers, 428 symbols, violations=0` |
