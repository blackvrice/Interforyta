# GraphicsUI 개발 진행 대시보드

**자동 생성:** [상태 정본](DEVELOPMENT_TASKS.json). 역사적 범위는 [P0~P10 상세](ROADMAP_STATUS.md), 신규 실행은 [P11~P19](EXTENSION_ROADMAP.md).
기준일: 2026-11-29

## 현재 작업

- 실제 실행: **없음**
- 다음 우선: **P11-11** 공통 Application Host 기반 — 미진행(착수 가능)
- 선행 충족은 환경/권한/실기 준비와 별개다. 완료는 해당 ID 범위의 검증을 뜻한다.

| 범위 | 전체 | 완료 | 진행중 | 미진행 | 차단 | QA 대기 | 완료율 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 기존 P0~P10 | 105 | 85 | 13 | 7 | 0 | 0 | 81.0% |
| 신규 P11~P19 | 87 | 10 | 0 | 74 | 3 | 0 | 11.5% |
| 전체 | 192 | 95 | 13 | 81 | 3 | 0 | 49.5% |
| P11 | 17 | 10 | 0 | 5 | 2 | 0 | 58.8% |
| P12 | 11 | 0 | 0 | 11 | 0 | 0 | 0.0% |
| P13 | 8 | 0 | 0 | 8 | 0 | 0 | 0.0% |
| P14 | 8 | 0 | 0 | 8 | 0 | 0 | 0.0% |
| P15 | 10 | 0 | 0 | 10 | 0 | 0 | 0.0% |
| P16 | 9 | 0 | 0 | 9 | 0 | 0 | 0.0% |
| P17 | 7 | 0 | 0 | 7 | 0 | 0 | 0.0% |
| P18 | 9 | 0 | 0 | 9 | 0 | 0 | 0.0% |
| P19 | 8 | 0 | 0 | 7 | 1 | 0 | 0.0% |

## 선행 충족, 착수 후보

| ID | 내용 | 환경 조건 |
|---|---|---|
| P11-06 | Metal 제품 렌더러 | macOS Metal 실제 물리 장치 필요 (가용성 확인 후 실제 실행). |
| P11-11 | 공통 Application Host 기반 | Linux X11 native/local commit, 외부 callback XIM 및 실제 서버 candidate spot 전달 완료. Preview feedback clause/visual styling과 macOS AppKit native protocol이 남으며 macOS 실행 환경이 필요. 실제 시스템 언어 IME·후보창 표시·physical Linux·Wayland 수용은 별개. |
| P13-01 | 대용량 문서 자료구조 비교 | 실행 시 확인 |

## 차단·QA 대기

| ID | 상태 | 이유 / 필요한 증거 |
|---|---|---|
| P11-05 | 차단 | Linux 실제 물리 Vulkan GPU/native desktop 수용 검증: 현재 isolated Docker 환경의 /dev/dri·/dev/dxg 미노출. Linux grayscale native provider/software oracle은 완료했지만 물리 화면·GPU 결과를 대체하지 않는다. Linux 색 글꼴·portable caret/cluster/IME 편집은 P13-06 범위. |
| P11-09 | 차단 | 원래 physical full-churn 증거 미충족. GTX validation-on 및 Intel UHD 770 독립 resize 메모리 증가; GraphicsSDK/driver 분리 조사 및 실제 장치 gate 필요. |
| P19-04 | 차단 | GitHub 계정 결제/지출 한도 해결 및 실제 CI 재실행이 필요하다. 최종 패키지 선행 조건도 별도 충족해야 한다. |

## 기존 미완료 작업

| ID | 상태 | 상세 이력 | 신규 실행 링크 |
|---|---|---|---|
| P1-07 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-10 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-11 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-12 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-13 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-14 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P1-15 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | 기존 연구 조건 유지 |
| P9-07 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P17-01, P17-02, P17-03, P17-04, P17-05, P17-06, P17-07 |
| P10-08 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P14-07, P19-02, P19-08 |
| P7-03 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P11-11, P13-06, P19-05 |
| P7-04 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P11-11, P13-06, P19-05 |
| P7-05 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P12-11, P19-05 |
| P7-06 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P12-05, P19-05 |
| P9-06 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P11-09, P18-08 |
| P10-01 | 진행중 | [기존 작업별 상태](ROADMAP_STATUS.md) | P18-01, P18-09 |
| P10-03 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P19-04, P19-05 |
| P10-04 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P19-02, P19-03 |
| P10-05 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P19-01 |
| P10-06 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P19-06, P19-07 |
| P10-07 | 미진행 | [기존 작업별 상태](ROADMAP_STATUS.md) | P19-08 |
