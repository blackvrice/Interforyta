# GraphicsUI Phase 3 아키텍처 결정 기록

2026-11-24에 **P3-05 핵심 설계와 P3-06 플랫폼·SDK·도구 설계**를 확정했다. ADR 0001~0009는 P3-07 최소 예제에서 확인할 계약과 제품 채택 조건을 정의한다. 제품 채택은 P3-07 최소 예제, 네 품질 게이트와 P3-08 기준선 수용을 거친다. **G2 CONDITIONAL · G3 BLOCKED**다. [동일 과제](../research/PHASE3_AUTHORING_MATRIX.md) · [평가](../research/PHASE3_EVIDENCE_ASSESSMENT.md) · [민감도](../research/PHASE3_WEIGHT_SENSITIVITY.md) · [품질 판정](../research/PHASE3_QUALITY_GATES.md)

| ID | 분야 | 상태 | 선택한 방향 |
|---|---|---|---|
| [0001](0001-authoring.md) | 작성 방식 | 설계 결정 · 제품 채택 대기 | typed C++ Builder와 XML + 제한 CSS, 검증된 공통 문서 |
| [0002](0002-lifecycle.md) | 컴포넌트와 수명 | P4-02 Core 트리·세대 계약 적용 | retained 트리, 단일 UI 소유 스레드, 세대 기반 해제 |
| [0003](0003-state.md) | 상태와 바인딩 | P4-03 Core 상태 계약 적용 | typed 트랜잭션, 읽기 전용 computed, 세대 기반 구독·작업자 FIFO |
| [0004](0004-layout.md) | 레이아웃 | P4-05 Core 기본 배치 적용 | Row/Column의 제약 기반 measure/arrange, overflow와 hit 영역 |
| [0005](0005-rendering.md) | 렌더 기록과 갱신 | P4-06 Core display list와 Mock 적용 | 도형·텍스트·클립, 순서 재현과 실패 기록 보존 |
| [0006](0006-style.md) | 스타일과 테마 | 설계 결정 · 제품 채택 대기 | typed 토큰·테마 개정·제한 규칙과 관련 경로 무효화 |
| [0007](0007-text-input.md) | 텍스트·IME·플랫폼 입력 | P4-04 Core 논리 입력 적용 | 라우팅·포커스·캡처, 플랫폼 텍스트·접근성 설계 |
| [0008](0008-sdk-adapter.md) | GraphicsSDK 어댑터와 Surface | 설계 결정 · P5-01 제품 화면 밖 경로 적용 | 고정 SDK를 사용하는 독립 어댑터, 대상·장치 세대와 펜스, D3D12 offscreen 우선 |
| [0009](0009-tooling-designer.md) | 개발 도구와 Designer 계약 | 설계 결정 · 제품 채택 대기 | 버전이 있는 공통 편집 문서와 개정별 Preview, 개발 런타임 로드와 배포 AOT 후보 |
| [0010](0010-gxml-gcss.md) | GXML·GCSS 공식 작성 방향 | 규격 초안·최소 실행 확인 | 기존 C++ Builder 유지, GXML·GCSS를 공통 IR로 변환, AOT 출력 후보 비교 |

## 선택 API 확인 과제

| 화면 | 같은 입력에서 확인할 결정 |
|---|---|
| Settings | C++·XML에서 동일한 typed 입력·오류·Save·테마 기록, 포커스 상실과 텍스트 확정·취소, 이전 대상 거부, 바인딩·진단 위치. [0001](0001-authoring.md) · [0003](0003-state.md) · [0006](0006-style.md) · [0007](0007-text-input.md) |
| Dashboard | 재사용 카드와 삽입·삭제·재정렬에서 키·세대, 크기 변경의 캐시와 전체 계산 일치, 같은 프레임 출력 및 증분 빌드 범위. [0002](0002-lifecycle.md) · [0004](0004-layout.md) · [0005](0005-rendering.md) · [0009](0009-tooling-designer.md) |
| Editor Shell | 등록 C++ 컴포넌트와 선언형 문서의 중첩 편집·Hot Reload 복구, 복합 배치·docking, offscreen Viewport 합성과 이전 대상 거부. [0004](0004-layout.md) · [0005](0005-rendering.md) · [0008](0008-sdk-adapter.md) · [0009](0009-tooling-designer.md) |

P3-07의 기능·사용성 비교는 최종 제품 API를 수용하기 위한 검사다. 공개 문법·ABI·파일 호환성, 통합 CPU·GPU·메모리·표시와 실제 플랫폼 수명 조건은 제품 단계의 차단 조건으로 유지한다. [기준선 초안](../PHASE3_DESIGN_BASELINE_DRAFT.md)

P3-05 검토에서 기존 독립 구현의 Release CTest 15개를 다시 실행했고 모두 통과했다. 현재 결정의 근거인 P3-01~04 보관 자료를 해시로 재확인했다. [등록된 회귀 항목](../../fixtures/phase3-quality-gates.json)

P3-06 검토에서 새 Release 빌드의 CTest 10개, 격리 Windows 입력 13건, D3D12 offscreen 25프레임이 통과했다. 실제 IME·보조기기, 제품 표시 및 다른 OS, IDE·상주 Preview와 XML/CSS 배포 AOT의 수용 조건을 각 ADR에 기록했다. [P3-06 실행 근거](../research/PHASE3_PLATFORM_TOOLING_ADRS.md)

P3-07에서는 C++ Builder와 XML/CSS가 같은 문서 검사기를 거치는 세 예제를 실행했다. 136프레임과 원본 진단·Designer·증분 빌드 및 화면 밖 Viewport 10단계를 확인했다. [P3-07 실행 근거](../research/PHASE3_SELECTED_API.md)

P3-08에서 ADR 0001~0009와 최소 예제의 근거를 기준선 문서에 반영했다. 제품 채택은 네 품질 게이트의 통합 증거와 G3 재판정을 기다린다. [설계 기준선과 미검증 항목](../PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)
