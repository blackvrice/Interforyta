# GraphicsUI 개발 진행 대시보드

**자동 생성:** [상태 정본](DEVELOPMENT_TASKS.json). 역사적 범위는 [P0~P10 상세](ROADMAP_STATUS.md), 신규 실행은 [P11~P35](EXTENSION_ROADMAP.md).
기준일: 2026-12-07

## 현재 작업

- 실제 실행: **없음**
- 다음 우선: **P29-06** 공식 테마 GCSS/GXML 전환 — 그룹 A (Graphics UI 자체 및 High Contrast) — 미진행(착수 가능)
- 선행 충족은 환경/권한/실기 준비와 별개다. 완료는 해당 ID 범위의 검증을 뜻한다.

| 범위 | 전체 | 완료 | 진행중 | 미진행 | 차단 | QA 대기 | 완료율 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 기존 P0~P10 | 105 | 85 | 13 | 7 | 0 | 0 | 81.0% |
| 신규 P11~P35 | 231 | 119 | 0 | 105 | 7 | 0 | 51.5% |
| 전체 | 336 | 204 | 13 | 112 | 7 | 0 | 60.7% |
| P11 | 26 | 19 | 0 | 4 | 3 | 0 | 73.1% |
| P12 | 22 | 11 | 0 | 11 | 0 | 0 | 50.0% |
| P13 | 11 | 7 | 0 | 4 | 0 | 0 | 63.6% |
| P14 | 16 | 8 | 0 | 8 | 0 | 0 | 50.0% |
| P15 | 23 | 13 | 0 | 10 | 0 | 0 | 56.5% |
| P16 | 15 | 6 | 0 | 9 | 0 | 0 | 40.0% |
| P17 | 10 | 3 | 0 | 7 | 0 | 0 | 30.0% |
| P18 | 16 | 7 | 0 | 9 | 0 | 0 | 43.8% |
| P19 | 16 | 8 | 0 | 7 | 1 | 0 | 50.0% |
| P20 | 5 | 5 | 0 | 0 | 0 | 0 | 100.0% |
| P21 | 2 | 2 | 0 | 0 | 0 | 0 | 100.0% |
| P22 | 1 | 1 | 0 | 0 | 0 | 0 | 100.0% |
| P23 | 3 | 3 | 0 | 0 | 0 | 0 | 100.0% |
| P24 | 3 | 3 | 0 | 0 | 0 | 0 | 100.0% |
| P25 | 2 | 2 | 0 | 0 | 0 | 0 | 100.0% |
| P26 | 3 | 2 | 0 | 0 | 1 | 0 | 66.7% |
| P27 | 7 | 7 | 0 | 0 | 0 | 0 | 100.0% |
| P28 | 6 | 6 | 0 | 0 | 0 | 0 | 100.0% |
| P29 | 15 | 6 | 0 | 9 | 0 | 0 | 40.0% |
| P30 | 5 | 0 | 0 | 5 | 0 | 0 | 0.0% |
| P31 | 4 | 0 | 0 | 4 | 0 | 0 | 0.0% |
| P32 | 5 | 0 | 0 | 5 | 0 | 0 | 0.0% |
| P33 | 4 | 0 | 0 | 2 | 2 | 0 | 0.0% |
| P34 | 3 | 0 | 0 | 3 | 0 | 0 | 0.0% |
| P35 | 8 | 0 | 0 | 8 | 0 | 0 | 0.0% |

## 선행 충족, 착수 후보

| ID | 내용 | 환경 조건 |
|---|---|---|
| P11-06 | Metal 제품 렌더러 | macOS Metal 실제 물리 장치 필요 (가용성 확인 후 실제 실행). |
| P29-06 | 공식 테마 GCSS/GXML 전환 — 그룹 A (Graphics UI 자체 및 High Contrast) | 실행 시 확인 |
| P29-07 | 공식 테마 GCSS/GXML 전환 — 그룹 B (Google Material 2/3/Dynamic/Compact) | 실행 시 확인 |
| P29-08 | 공식 테마 GCSS/GXML 전환 — 그룹 C (Windows Fluent2/Metro/Aero/Classic) | 실행 시 확인 |
| P29-09 | 공식 테마 GCSS/GXML 전환 — 그룹 D (macOS Aqua/Modern/Glass) | 실행 시 확인 |
| P29-10 | 공식 테마 GCSS/GXML 전환 — 그룹 E (Linux Adwaita/Breeze/GTK Classic/Qt Fusion) | 실행 시 확인 |
| P29-11 | 공식 테마 GCSS/GXML 전환 — 그룹 F (인기 디자인 시스템 Carbon/Ant/Bootstrap/Primer/Shadcn/Nord/Catppuccin/Dracula) | 실행 시 확인 |
| P29-12 | 공식 테마 GCSS/GXML 전환 — 그룹 G (전문 앱 및 접근성·경량 테마) | 실행 시 확인 |
| P30-01 | 통합 Resource Compiler 및 리소스 파이프라인 구축 | 실행 시 확인 |
| P31-01 | 실제 Graphics UI Designer GUI 편집기 완성 | 실행 시 확인 |
| P31-04 | GXML/GCSS 개발 도구(LSP/Formatter/Rename/Token·Template Part 완성) 통합 | 실행 시 확인 |
| P32-00 | 기존 P26-02 Core API Smoke 예제 보존 및 Interactive GUI 스위트 분리 | 실행 시 확인 |
| P33-01 | Windows Native 플랫폼 통합 완성 (Tray/Notification/Hotkey/Clipboard/DnD/DPI/UIA/IME) | 실행 시 확인 |
| P34-01 | 기존 C ABI v1 계약 보완 (Owner Thread 검증·DLL Export·Calling Convention) | 실행 시 확인 |
| P35-00 | 기존 P26-03 Offscreen 성능 기준선 보존 및 회귀 대조 체계 구축 | 실행 시 확인 |

## 차단·QA 대기

| ID | 상태 | 이유 / 필요한 증거 |
|---|---|---|
| P11-05 | 차단 | Linux 실제 물리 Vulkan GPU/native desktop 수용 검증: 현재 isolated Docker 환경의 /dev/dri·/dev/dxg 미노출. Linux grayscale native provider/software oracle은 완료했지만 물리 화면·GPU 결과를 대체하지 않는다. Linux 색 글꼴·portable caret/cluster/IME 편집은 P13-06 범위. |
| P11-11 | 차단 | Linux X11 inline/XIM spot/supportable feedback 및 Settings 시각 표시 완료. P11-18 순수 no-string XIM wire는 libX11 transport 제약, macOS AppKit integration은 실행 환경 미가용. 실제 시스템 언어 IME/candidate UI·Wayland·physical Linux는 별도 수용. |
| P11-18 | 차단 | 현재 Ubuntu libX11 1.8.7의 공개 XIM callback에서 no-string wire의 feedback array가 손실되어 deletion과 구별 불가. 공개 API가 정보를 전달하는 libX11/별도 backend 검증 환경 필요. 시스템 패치·비공개 Xlib transport 가로채기는 하지 않음. |
| P19-04 | 차단 | GitHub 계정 결제/지출 한도 해결 및 실제 CI 재실행이 필요하다. 최종 패키지 선행 조건도 별도 충족해야 한다. |
| P26-03 | 차단 | Windows D3D12 물리 GPU(GTX 1660 SUPER) 1080p/4K 및 WARP validation 실측·봉인은 완료했으나, Linux 물리 Vulkan GPU 및 macOS 물리 Metal GPU 장비가 현재 Windows 단독 호스트에 없어 3-OS 물리 실기 수용이 차단됨. |
| P33-02 | 차단 | 현재 Windows 단독 호스트 환경으로 Linux 데스크톱/물리 Vulkan GPU 실기 환경 필요. |
| P33-03 | 차단 | 현재 Windows 단독 호스트 환경으로 macOS 물리 장치 및 Xcode/Metal SDK 필요. |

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
