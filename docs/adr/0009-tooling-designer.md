# ADR 0009 — 개발 도구와 Designer 계약

상태 **제안**.

Designer는 버전이 있는 문서 모델, 안정 ID 기반 편집 트랜잭션과 Preview 프로세스 인터페이스를 사용한다. 사용자 C++와 생성 산출물의 소유권을 분리하고, 가능한 속성·명령만 typed 스키마로 노출한다. 진단에는 원본 파일·위치와 모델 ID를 담는다. 개발 중 런타임 로드와 배포 시 AOT를 비교한다. Hot Reload는 새 문서의 사전 검사 뒤 유효한 인스턴스에만 커밋한다. [C2 빌드·진단](../research/CONTROLLED_CHANGE_REPORT.md) · [Designer 편집 계약](../PHASE3_DESIGN_BASELINE_DRAFT.md#designer-모델과-편집-계약)

직접 생성 코드 편집은 간단하지만 재생성·손실·양방향 동기화 비용이 있다. 공통 편집 모델은 undo와 검증을 공유할 수 있고 모델과 모든 프런트엔드의 유지 비용이 생긴다. Sandbox Studio는 소비자 시나리오로 참고한다. 도구 채택에는 실제 round-trip, undo/redo, 증분 빌드·미리보기, IDE 속성 완성과 별도 소비자 연동이 필요하다.

공통 편집 모델을 고정 Editor Shell에 적용해 C++ 정의의 XML 왕복, Stable ID, 실행 취소/다시 실행을 검증했다. Preview는 후보 세션을 먼저 평가하고 성공하면 교체한다. 두 오류의 XML 위치와 모델 ID를 확인했다. 중첩 스키마, 증분 무효화 범위, IDE·소비자 연동은 채택 조건으로 남아 있다. [실행 근거](../research/PHASE3_DESIGNER_ROUNDTRIP.md)

고정 Editor Shell의 증분 실험에서 XML의 런타임 적용은 네이티브 빌드 작업을 발생시키지 않았다. C++ 문서 소스는 별도 오브젝트 한 개를 컴파일하고 두 호스트를 다시 링크했다. 중첩 컴포넌트의 공유 테마·에셋 의존성과 상주 Preview 갱신 비용을 추가로 확인한다. [증분 실행 근거](../research/PHASE3_EDITOR_INCREMENTAL.md)

중첩 Inspector 실험에서 공유 레이아웃 변경이 두 인스턴스에 전달됐다. 잘못된 스타일은 C++·XML 호출 위치를 보고하고 유효 Preview를 보존했다. 테마·에셋·중첩 사용자 소스의 동기화는 채택 조건으로 남아 있다. [중첩 편집 근거](../research/PHASE3_NESTED_EDITOR_STYLE.md)
