# GraphicsUI 개발 인수인계

2026-11-24. GraphicsUI는 C++23/CMake 개발 버전 `0.0.1`이다. P3-10~15는 GXML·GCSS **0.1.0-preview**의 채택·문법 초안·공통 IR 설계·최소 실행·로드맵 정리다. 제품용 Core가 필요한 P4 이후와 P3-08 최종 승인은 **G3 BLOCKED** 조건을 유지한다. [로드맵 상세](ROADMAP_STATUS.md) · [설계 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md)

- 작업 시작 시 `git status --short --branch`, 최근 커밋, [로드맵](ROADMAP.md)을 확인한다. 기존 사용자 변경과 원자료는 보존한다. GraphicsSDK와 Sandbox는 별도 프로젝트다. SDK 안정 입력은 [pin과 호환성 규칙](GRAPHICSSDK_COMPATIBILITY.md)을 따른다.
- GXML/GCSS는 [GXML 문법·스키마](GXML_SPEC.md), [GCSS Core와 확장](GCSS_SPEC.md), [컴파일러·IR·Designer·LSP](GXML_COMPILER.md)부터 확인한다. CLI `tools/gxmlc.py`는 Expat과 기존 `gui_dsl_codegen`을 사용한다. 기존 DSL·마크업·Builder의 진입점을 유지한다.
- 독립 옵션은 `GUI_BUILD_GXML_STUDY=ON`, 대상은 `gui_gxml_study`, 회귀는 `gxml_compiler_contracts`다. 지정한 실행 결과와 입력 해시는 새 출력 위치에 보존한다. Release/ASan·성능 재현 경로는 실험 보고서에 있다. [검사·빌드 명령](research/GXML_PHASE3_REPORT.md#재현)
- 다음 언어 구현 범위는 문법·스키마·GCSS Core 확대다. 제품 G3 수용 전에는 독립적인 위험 검증만 진행한다. 네이티브·Binary UI·Bytecode·Hybrid의 실제 비교, 제품 저장 포맷, Designer/LSP, GCSS 확장과 실제 플랫폼 GPU는 아직 수용 전이다. [후속 구현 지도](ROADMAP.md#p3-언어-보완과-후속-구현)
