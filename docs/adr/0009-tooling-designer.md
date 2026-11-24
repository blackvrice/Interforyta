# ADR 0009 — 개발 도구와 Designer 계약

상태 **설계 결정 · 제품 채택 대기**. 결정일 **2026-11-24**.

## Designer와 Hot Reload

- Designer는 `schema_version`, `document_id`, `revision`과 안정 ID를 가진 공통 문서·컴포넌트 스키마를 편집한다. Inspector는 스키마에 등록한 속성·슬롯·바인딩·명령을 사용한다. Designer의 편집 요청은 `expected_revision`과 대상 ID를 확인한 뒤 원자적으로 적용한다. 성공한 요청에 undo/redo를 기록하고 알 수 없는 확장과 사용자 C++ 본문은 편집 모델의 읽기 전용 소유 영역으로 보존한다. 스키마 마이그레이션은 원본과 오류 위치를 보존하는 별도 작업이다.
- 호스트가 파일 변경을 수집하고 Preview에 개정별 후보를 준비한다. 후보 문서·스타일·테마·에셋 참조와 typed binding을 검증한 뒤 UI 소유 스레드에서 최신 후보를 한 번에 발행한다. 실패한 후보는 진단을 남기며 마지막 유효 Preview를 유지한다. 안정 ID·등록 타입·상태 스키마가 일치하는 인스턴스에 상태와 선택을 전달하고 교체된 핸들은 만료시킨다.
- Designer, Preview, IDE가 문서 스키마와 진단 계약을 공유한다. Designer의 Canvas·Inspector와 독립 소비자의 연결은 등록 정보와 Preview 인터페이스에 둔다. 프로젝트별 명령·에셋은 소비자 어댑터가 해석한다. [문서와 편집 경계](../PHASE3_DESIGN_BASELINE_DRAFT.md#designer-모델과-편집-계약)

원문 또는 생성 코드 직접 편집과 typed 편집 트랜잭션을 비교했다. typed 방식은 표현 범위를 등록 스키마로 제한하고 Preview 검증·undo와 소스 위치를 공유한다. 지원 표현과 양방향 변환은 스키마 변경 시 함께 유지해야 한다. 고정 Editor와 중첩 Inspector에서 왕복·undo/redo·공유 레이아웃 변경·잘못된 입력의 Preview 보존을 검증했다. [Designer 왕복](../research/PHASE3_DESIGNER_ROUNDTRIP.md) · [중첩 Inspector](../research/PHASE3_NESTED_EDITOR_STYLE.md)

## 로딩·빌드·배포

개발과 Designer의 기본 경로로 XML + 제한 CSS 런타임 로드를 선택한다. typed C++ Builder와 파싱한 선언형 문서는 같은 문서 스키마와 검증 절차를 거친다. 배포 기본 후보는 같은 유효 문서를 생성하는 typed C++ AOT와 원본 위치 매핑이다. Designer는 사용자 작성 파일을 소유 영역에 맞춰 편집하고 AOT 산출물은 빌드에서 재생성한다.

빌드는 입력 문서·해결한 스타일·테마·에셋 참조·스키마·생성기 버전을 의존성으로 선언한다. 생성기와 검사기가 모두 성공한 후 새 산출물을 발행한다. 실험의 기존 DSL AOT는 AST 동등성, 소스 매핑, 증분 계약의 근거다. 선택한 XML/CSS의 제품 AOT 채택은 동일 문서·오류·소스 맵 및 실제 패키징의 확인을 조건으로 둔다. 고정 Editor 실험의 저장 후 기록 반환 중앙값은 XML 22.63 ms, C++ 1,387.90 ms였으며 각각 새 Preview 프로세스를 사용했다. [증분 Preview 빌드](../research/PHASE3_EDITOR_INCREMENTAL.md) · [DSL AOT 증분 근거](../research/DSL_AOT_REGENERATION_REPORT.md)

## 디버깅·프로파일링과 재검토 조건

진단은 오류 종류·원본 파일과 범위·문서/노드 ID·개정을 보고한다. 트리·binding·layout·렌더 기록을 같은 프레임 ID로 연결한다. 프로파일링은 CPU 파싱·검증·준비·커밋·빌드와 CPU 제출·펜스 대기를 개별 구간으로 기록한다. GPU 실행 타임스탬프와 OS 표시 시점도 각각 기록하고 측정할 수 없는 값은 `null`로 남긴다. 상주 Preview의 변경 감시, 테마·에셋 의존성 전체, IDE 속성 완성·진단과 독립 소비자 통합은 추가 검증이 필요하다. [P3-06 재검증](../research/PHASE3_PLATFORM_TOOLING_ADRS.md)

P3-07에서 등록된 중첩 컴포넌트의 문서·스타일 변경, 오류와 충돌에 대한 Preview 보존, 선택·상태 전달, 원본 진단을 확인한다. 스키마 또는 소유권 제약으로 원문 보존·증분 빌드·런타임 동등성을 입증할 수 없으면 해당 편집 범위와 배포 기본 경로를 재검토한다. 실제 IDE와 상주 Preview 수용은 P8 작업에서 확인한다. [선택 API 확인 과제](README.md#선택-api-확인-과제)
