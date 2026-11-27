# P11-00 · GUI-UP-13 기본 경고 수정 검증

- 기준: 2026-11-27, GraphicsUI HEAD `986fb3ba2cc000cb0f40f0a4ea9a5034f02093a2` + `src/core/layout.cpp` 한 줄 수정.
- 원인: `LayoutPass::run()`에서 `fail()`의 반환값은 필요 없지만 `[[nodiscard]]`를 무시하고 있었다. trace를 채우는 부수 효과만 명시적으로 사용하고 기존 `result` 반환을 유지한다.
- MSVC 19.44.35228.0, Windows SDK 10.0.26100.0, CMake 4.3.1, Python 3.14.5, VS 17 2022 x64, Release /W4. SDK adapter 및 competitor 선택 없이 새로운 `out/p11-baseline-01`에 빌드.
- 새 Core 전체 컴파일 및 layout/inspector 대상 빌드 성공; 출력에 C4834 없음. GPU 실행 및 제품 전체 회귀는 이번 범위가 아니다.
- CTest 4/4 PASS: `core_layout_contracts` (0.03s), `core_inspector_contracts` (0.04s), `core_layout_debugger_contracts` (0.02s), `core_binding_inspector_contracts` (0.02s). 0 failed, total 0.17s.

```powershell
cmake -S . -B out/p11-baseline-01 -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON "-DPython3_EXECUTABLE=<Python 3.11+ executable>"
cmake --build out/p11-baseline-01 --config Release --target gui_core_layout_tests gui_core_inspector --parallel 6
ctest --test-dir out/p11-baseline-01 -C Release -R "^core_(layout_contracts|inspector_contracts|layout_debugger_contracts|binding_inspector_contracts)$" --output-on-failure
```

P11-00 완료. GUI-UP-13 이외의 renderer/IDE/Designer 기능 완료로 사용하지 않는다.

## 확장 로드맵 등록부 검증

- `tools/development_roadmap.py --write`, `--check` 성공: 기존 105 + 신규 82 = 187 ID, GUI-UP 14개 매핑, 선행 그래프·문서 동기화 검사.
- Python 단위 테스트 11/11 PASS (중복 ID, unknown/cycle, 완료 증거/선행 조건, 차단/활성 상태, 요구 연결, legacy 상태 projection, 생성 문서 drift, next readiness).
- CTest 통합 6/6 PASS: 위 네 Core 검사와 `development_roadmap_contracts`, `development_roadmap_sync`. 0 failed, total 0.61s.
