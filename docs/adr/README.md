# GraphicsUI Phase 3 아키텍처 결정 기록

2026-11-24에 **P3-05 핵심 설계 선택을 확정**했다. ADR 0001~0006은 P3-07에서 검증할 조합과 제품 채택 조건을 정의한다. ADR 0007~0009는 P3-06 제안이다. 제품 채택은 P3-07 최소 예제, 네 품질 게이트와 P3-08 기준선 수용을 거친다. **G2 CONDITIONAL · G3 BLOCKED**다. [동일 과제](../research/PHASE3_AUTHORING_MATRIX.md) · [평가](../research/PHASE3_EVIDENCE_ASSESSMENT.md) · [민감도](../research/PHASE3_WEIGHT_SENSITIVITY.md) · [품질 판정](../research/PHASE3_QUALITY_GATES.md)

| ID | 분야 | 상태 | 선택한 방향 |
|---|---|---|---|
| [0001](0001-authoring.md) | 작성 방식 | 설계 결정 · 제품 채택 대기 | typed C++ Builder와 XML + 제한 CSS, 검증된 공통 문서 |
| [0002](0002-lifecycle.md) | 컴포넌트와 수명 | 설계 결정 · 제품 채택 대기 | retained 트리, 단일 UI 소유 스레드, 세대 기반 취소·해제 |
| [0003](0003-state.md) | 상태와 바인딩 | 설계 결정 · 제품 채택 대기 | typed 명령·트랜잭션, observable 및 읽기 전용 computed |
| [0004](0004-layout.md) | 레이아웃 | 설계 결정 · 제품 채택 대기 | 제약 기반 measure/arrange, 관련 measure 캐시와 전체 계산 참조 |
| [0005](0005-rendering.md) | 렌더 기록과 갱신 | 설계 결정 · 제품 채택 대기 | 불변 display list, 전체 재생 기준과 검증된 dirty 갱신 |
| [0006](0006-style.md) | 스타일과 테마 | 설계 결정 · 제품 채택 대기 | typed 토큰·테마 개정·제한 규칙과 관련 경로 무효화 |
| [0007](0007-text-input.md) | 텍스트·IME·플랫폼 입력 | 제안 | P3-06 검토 |
| [0008](0008-sdk-adapter.md) | GraphicsSDK 어댑터와 Surface | 제안 | P3-06 검토 |
| [0009](0009-tooling-designer.md) | 개발 도구와 Designer 계약 | 제안 | P3-06 검토 |

## 선택 API 확인 과제

| 화면 | 같은 입력에서 확인할 결정 |
|---|---|
| Settings | C++·XML에서 동일한 typed 입력·오류·Save·테마 기록, 실패 후 상태 보존, 바인딩·진단 위치. [0001](0001-authoring.md) · [0003](0003-state.md) · [0006](0006-style.md) |
| Dashboard | 재사용 카드와 삽입·삭제·재정렬에서 키·세대, 크기 변경의 캐시와 전체 계산 일치, 같은 프레임 출력 및 증분 빌드 범위. [0002](0002-lifecycle.md) · [0004](0004-layout.md) · [0005](0005-rendering.md) |
| Editor Shell | 스키마에 등록한 C++ 컴포넌트와 선언형 문서, 편집 왕복과 rollback, 복합 배치 및 Viewport·docking 경계. [0001](0001-authoring.md) · [0004](0004-layout.md) · [0005](0005-rendering.md) · [0009](0009-tooling-designer.md) |

P3-07의 기능·사용성 비교는 최종 제품 API를 수용하기 위한 검사다. 공개 문법·ABI·파일 호환성, 통합 CPU·GPU·메모리·표시와 실제 플랫폼 수명 조건은 제품 단계의 차단 조건으로 유지한다. [기준선 초안](../PHASE3_DESIGN_BASELINE_DRAFT.md)

P3-05 검토에서 기존 독립 구현의 Release CTest 15개를 다시 실행했고 모두 통과했다. 현재 결정의 근거인 P3-01~04 보관 자료를 해시로 재확인했다. [등록된 회귀 항목](../../fixtures/phase3-quality-gates.json)
