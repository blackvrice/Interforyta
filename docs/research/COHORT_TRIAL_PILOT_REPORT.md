# P1-10 독립 참여군 운영 파일럿

참가자에게 과제를 발급하고 수정본을 실제 빌드와 화면 밖 렌더링으로 검증하는 흐름을 운영자가 실행했다. Qt Quick, Slint, Dear ImGui, RmlUi의 변경·진단 슬롯을 한 번씩 수행했다. 운영자는 수정 방법과 주입 위치를 알고 진행했다. 파일럿 경과는 본 실험 통계의 집계 대상에서 제외했다. [등록 규약](COHORT_TRIAL_PROTOCOL.md)

## 검증 결과

운영 파일럿은 변경·진단 **8슬롯**과 **네이티브 관찰 96개**를 확인했다. Qt의 잘못된 접두사는 미리보기에서 거부됐고 Dear ImGui의 의도한 컴파일 오류는 빌드에서 거부됐다. 수정 후 두 슬롯도 통과했다. 진단 과제 사본에는 실패 증상과 배정된 소스만 담겼다. 초기 격리 폴더 생성 오류를 수정했다. RmlUi의 화면 마지막 줄에 걸린 초기 접두사 `Queue:`를 `Stack:`으로 바꾸고 같은 픽셀 검사를 적용했다. [파일럿 요약과 해시](../../benchmarks/results/authoring-prototypes/2026-11-23/cohort-operator-pilot-01/summary.json) · [참가자용 진단 과제 예시](../../benchmarks/results/authoring-prototypes/2026-11-23/cohort-operator-pilot-01/public-diagnosis-example.json) · [초기 픽셀 검사 실패 기록](../../benchmarks/results/authoring-prototypes/2026-11-23/cohort-preparation-01/summary.json)

Release CTest **136개**, Python **457개**를 통과했다. [전체 회귀 감사](../../benchmarks/results/authoring-prototypes/2026-11-23/cohort-contract-audit-02.json)

## 본 실험 상태

독립 AI 4세션과 사람 경험군 8명에게 96슬롯을 배정할 계획이다. 현재 참여자 등록과 실제 슬롯 실행은 각각 0이다. 독립 작성 TTM, 원인 발견 TTD, 복구 시간은 결측이다. 참여자가 등록되면 그룹별 순서를 적용하고 실제 작업과 누락·실패·경험 차이를 분석할 수 있다. [상세 로드맵](../ROADMAP_STATUS.md#p1-10)
