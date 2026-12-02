# GraphicsUI 개발 진행 대시보드

**자동 생성:** [상태 정본](DEVELOPMENT_TASKS.json). 역사적 범위는 [P0~P10 상세](ROADMAP_STATUS.md), 신규 실행은 [P11~P19](EXTENSION_ROADMAP.md).
기준일: 2026-12-02

## 현재 작업

- 실제 실행: **없음**
- 다음 우선: **P11-06** Metal 제품 렌더러 — 미진행(착수 가능)
- 선행 충족은 환경/권한/실기 준비와 별개다. 완료는 해당 ID 범위의 검증을 뜻한다.

| 범위 | 전체 | 완료 | 진행중 | 미진행 | 차단 | QA 대기 | 완료율 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 기존 P0~P10 | 105 | 85 | 13 | 7 | 0 | 0 | 81.0% |
| 신규 P11~P19 | 137 | 63 | 0 | 69 | 5 | 0 | 46.0% |
| 전체 | 242 | 148 | 13 | 76 | 5 | 0 | 61.2% |
| P11 | 20 | 12 | 0 | 4 | 4 | 0 | 60.0% |
| P12 | 21 | 10 | 0 | 11 | 0 | 0 | 47.6% |
| P13 | 10 | 6 | 0 | 4 | 0 | 0 | 60.0% |
| P14 | 16 | 8 | 0 | 8 | 0 | 0 | 50.0% |
| P15 | 20 | 10 | 0 | 10 | 0 | 0 | 50.0% |
| P16 | 14 | 5 | 0 | 9 | 0 | 0 | 35.7% |
| P17 | 9 | 2 | 0 | 7 | 0 | 0 | 22.2% |
| P18 | 15 | 6 | 0 | 9 | 0 | 0 | 40.0% |
| P19 | 12 | 4 | 0 | 7 | 1 | 0 | 33.3% |

## 선행 충족, 착수 후보

| ID | 내용 | 환경 조건 |
|---|---|---|
| P11-06 | Metal 제품 렌더러 | macOS Metal 실제 물리 장치 필요 (가용성 확인 후 실제 실행). |

## 차단·QA 대기

| ID | 상태 | 이유 / 필요한 증거 |
|---|---|---|
| P11-05 | 차단 | Linux 실제 물리 Vulkan GPU/native desktop 수용 검증: 현재 isolated Docker 환경의 /dev/dri·/dev/dxg 미노출. Linux grayscale native provider/software oracle은 완료했지만 물리 화면·GPU 결과를 대체하지 않는다. Linux 색 글꼴·portable caret/cluster/IME 편집은 P13-06 범위. |
| P11-09 | 차단 | 원래 physical full-churn 증거 미충족. P11-19 2GPU 순수 네이티브 대조에서 SDK 누수 0B 확인 및 외부 원인 확정: GTX 1660 SUPER는 Microsoft D3D12 Full GBV state-tracking(+147.25 MiB; off/cpu_debug/gbv_no_tracking 모두 +0.00 MiB), Intel UHD 770은 Intel DXGI 드라이버(+487.32 MiB) + GBV(+147.44 MiB). 업스트림 런타임/드라이버 수정 또는 사용자 승인 정책 개정(cpu_debug full-churn + full_gbv fixed-surface 이중 게이트) 필요. |
| P11-11 | 차단 | Linux X11 inline/XIM spot/supportable feedback 및 Settings 시각 표시 완료. P11-18 순수 no-string XIM wire는 libX11 transport 제약, macOS AppKit integration은 실행 환경 미가용. 실제 시스템 언어 IME/candidate UI·Wayland·physical Linux는 별도 수용. |
| P11-18 | 차단 | 현재 Ubuntu libX11 1.8.7의 공개 XIM callback에서 no-string wire의 feedback array가 손실되어 deletion과 구별 불가. 공개 API가 정보를 전달하는 libX11/별도 backend 검증 환경 필요. 시스템 패치·비공개 Xlib transport 가로채기는 하지 않음. |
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
