# GraphicsUI 작업별 상세 현황

기준일: **2026-11-27 · Asia/Seoul**. [전체 로드맵](ROADMAP.md)과 함께 갱신한다.

기존 105개 작업은 **완료85 · 진행중13 · 미진행7**이다. 완료는 각 행의 검증 범위를 따른다.
두 headless 제품 예제와 설치 소비자가 G4를 통과했다. P5-01~06에서 D3D12 화면 밖 렌더와 제출 자원, 숨긴 swapchain 리사이즈, 장치 복구를 검증했다.
진행중은 실제 구현 부족, 검증 부족, 비교 조건 부족, 사용자 환경 대기를 아래에서 구분한다.
신규 P11~P19와 전체 진행률은 [정본 대시보드](DEVELOPMENT_STATUS.md) 및 [확장 로드맵](EXTENSION_ROADMAP.md)에서 확인한다. 기존 상태 셀과 신규 문서는 [DEVELOPMENT_TASKS.json](DEVELOPMENT_TASKS.json)에서 동기화하며 기존 증거·설명은 보존한다.

<a id="current"></a>
## 기존 단계 전환 시점 기록

| 구분 | 작업 | 실제 상태 |
|---|---|---|
| 확장 개발 포커스 | [정본 대시보드](DEVELOPMENT_STATUS.md#현재-작업) | P11~P19 확장으로 전환. 실제 진행 상태와 다음 우선 ID를 정본에서 생성한다. |
| 직전 작업 | [P10-02 최적화 완료 판정](P10_02_COMPLETION.md) | **완료(Windows 범위)**. 후보별 채택·미채택·Media 보류 증거 보존. |
| 기준선 확보 | [P10-01 Windows 제품 기준선](PRODUCT_BASELINE.md) | **진행중**. Windows 18라운드 완료; 전체 플랫폼·선행 gate 별도. |
| 물리 GPU 환경 대기 | [P9-06 실제 surface-churn](EDITOR_VIEWPORT_REUSE.md) | **진행중**. GTX와 Intel UHD 770에서 독립 native resize 메모리 증가를 재현했다. 이전 고정 표면·WARP 통과와 구분한다. |
| 플랫폼 실기 대기 | [P7-06 플랫폼 품질](#p7-06) | Win32 자동 검증을 마쳤고 모니터 이동·외부 드래그·시스템 클립보드와 다른 OS 확인이 남았다. |
| 보조기기 환경 대기 | [P7-05 접근성](#p7-05) | Windows UI Automation 자동 검증을 마쳤고 실제 스크린 리더와 Linux·macOS 접근성 어댑터 작업이 남았다. |
| Linux·macOS 실제 입력 대기 | [P7-04 Linux·macOS 텍스트 입력](#p7-04) | 두 플랫폼 자동 검증을 마쳤고 실제 데스크톱 입력기 확인이 남았다. |
| Windows 실제 입력 대기 | [P7-03 Windows IME 조합](#p7-03) | 자동 검증을 마쳤고 실제 세 언어 입력과 후보창 표시 확인이 남았다. |
| 사용자 확인 완료 | [P5-07 실제 표시·Viewport·계측](#p5-07) | **완료**. 사용자가 Win32 표시를 직접 확인했다. 자동 표시 지연은 미측정이다. |
| Phase 4 착수 승인 | [P3-08 설계 기준선](#phase4-entry) | **사용자 승인 완료**. G3 기술 판정은 **BLOCKED**다. |
| 참여자 대기 | [P1-10 AI·사람군과 순서 편향 통제](#p1-10) | 운영 파일럿 8슬롯 통과. 본 실험 0/96슬롯. |
| 별도 환경 대기 | [P1-11 실제 창 표시](#p1-11) · [P1-12 R3 idle 본 재측정](#p1-12) | 작업 PC 사용과 겹치지 않는 표시·전경 환경을 확보한 뒤 재개한다. |

`▶`는 다음 우선 관리 과제1개다. 실제 실행과 후속 구현의 착수 여부는 반드시 별도로 적는다.
작업을 시작·전환·완료할 때 이 표와 로드맵의 포커스 행을 함께 갱신한다.

## 진행중13개 — 끝난 부분과 미완료 이유

<a id="p10-01-active"></a>
### P10-01 제품 성능 기준선

- **끝난 부분.** 실제 Windows Settings의 재페인트·언어 팝업 열기/닫기와 Media/Game의 고정 표면 반복 편집을 선정했다. validation-on correctness 6/6, Release validation-off 18라운드·4,080 Present·254,084,880픽셀 검증. 각 환경의 CPU/GPU/memory/대기/cycle 분포와 참조 지문을 기록했다. Release 113/113·Core-only 설치 소비자 6/6·ASan 7/7 통과.
- **미완료 이유와 다음 행동.** Windows 기준선 자체는 완료했다. P7 플랫폼·P9-06 실제 surface 수용 및 다른 플랫폼의 동일 제품 workload 성능 조건이 남았다. P10-02의 동일 Windows workload 대조는 완료했으며 Media의 새 최적화 strict USER gate 실패를 제품 수용으로 대체하지 않는다. [기준선](PRODUCT_BASELINE.md)

<a id="p9-06-active"></a>
### P9-06 전문 앱 통합 회귀·장시간

- **끝난 부분.** 실제 입력·GPU 경로의 반복 편집, resize·분리·복원·종료, 자원과 유휴 샘플러, 불투명 Viewport 직접 합성과 같은 HWND·swapchain 재사용을 검증했다. 최종 WARP validation에서 Media 230회·Game 229회, 총 150,105,568픽셀을 대조했다. 각 활성 60초·유휴 20초, 자원·핸들 동일, 유휴 Present/CPU 0이었다. Release 전체 108/108, 설치 Core 소비자 6/6 통과. 기본 ASan은 13/15(두 soak 메모리 기준 실패), 격리 크기 제한 대조 2/2였다.
- **미완료 이유.** GTX 1660 SUPER validation-on에서 Media와 Game의 메모리 추세 기준 실패가 재현됐다. UI 없는 고정 SDK 텍스처 생성·해제 400회 진단에서도 warmup 뒤 +122.00 MiB, validation-off에서는 0.00 MiB였으며 SDK 자원은 0이었다. SDK·드라이버·validation 조합을 분리 검토해야 한다.
- **추가 구현 및 검증.** `Options::reuse_viewport_textures`의 12개/명목 64MiB 캐시를 두 편집기에 적용했다. GTX validation-on 고정 표면 각 300초+20초에서 2,285회·788,876,026픽셀, 메모리 peak Media +1.56 MiB·Game +3.42 MiB, 유휴 0을 검증했다. 최종 WARP full-churn 446회·145,887,904픽셀과 Release 109/109·ASan 기능 14/14·설치 소비자 6/6 통과. [추가 보고서](EDITOR_VIEWPORT_REUSE.md).
- **남은 실패.** 최신 구현의 동일 full-churn 실행은 Media 15.55초 +91.17 MiB, Game 15.33초 +96.80 MiB에서 중단됐다. SDK만 사용하는 400회 swapchain resize는 GTX validation-on +161.99 MiB, off 0.00 MiB였다. Intel UHD 770에서도 동일 독립 시험에서 validation-on +634.55 MiB, off +487.19 MiB를 관측해 현재 대체 물리 GPU도 수용 환경이 아니다.
- **완료 판정과 다음 작업.** SDK·GBV·드라이버의 native 표면 resize 한계를 해결하거나 독립 GPU/runtime 조건에서 원래 물리 GPU 300초 활성·20초 유휴를 검증한다. 고정 표면 diagnostic을 full-churn 수용으로 사용하지 않는다. [판정과 재현](EDITOR_INTEGRATION.md) · [원자료](../benchmarks/results/phase9/2026-11-26/editor-viewport-reuse-01/manifest.json)

<a id="p7-06"></a>
### P7-06 플랫폼 품질

- **끝난 부분.** 두 Win32 Settings 창의 표면과 입력 세션을 분리했다. WARP와 GTX 1660 SUPER에서 100%·125%·200% DPI, 포커스·캡처·IME 수명, 혼합 문자의 그래핌 경계와 OLE 드롭을 검증했다. [동작과 재현](WINDOWS_PLATFORM.md) · [자동 검증 결과](../benchmarks/results/phase7/2026-11-25/windows-platform-02/summary.json)
- **미완료 이유.** DPI 자동 검증은 창에 배율 메시지를 전달한다. OLE 자동 검증은 등록된 대상에 테스트 데이터 객체를 전달한다. 실제 다중 모니터 이동과 외부 창에서 마우스로 드롭하는 절차, 시스템 클립보드, Linux·macOS 플랫폼 품질 경로가 남아 있다.
- **완료 판정.** 실제 다중 배율과 창 전환, OS별 텍스트 전송에서 배치·포커스·캡처·입력 세션 수명·혼합 문자 방향을 확인한다.

<a id="p7-05"></a>
### P7-05 접근성

- **끝난 부분.** 실제 Settings 트리, 레이아웃과 상태에서 접근성 노드를 구성했다. 격리 데스크톱의 Windows UI Automation 클라이언트에서 역할·이름·값·포커스, 이름과 범위 쓰기, 토글·저장, 이름 변경과 저장 실행 알림, 제거된 provider 거부를 검증했다. [동작과 재현](WINDOWS_ACCESSIBILITY.md) · [자동 검증 결과](../benchmarks/results/phase7/2026-11-25/windows-accessibility-01/summary.json)
- **미완료 이유.** 실제 Narrator·NVDA 읽기와 키보드 순회 관찰, Linux·macOS 접근성 어댑터가 남아 있다. Windows의 언어 선택 목록은 키보드 조작 경로를 사용하며 전용 접근성 옵션 노드는 후속이다.
- **완료 판정.** 대상 OS의 보조기기로 역할·이름·값·활성 상태·포커스와 조작 결과를 확인하고, 화면 변화와 알림 관찰을 기록한다.

<a id="p7-04"></a>
### P7-04 Linux·macOS 텍스트 입력

- **끝난 부분.** GTK4와 AppKit 예제를 Settings의 조합·선택·확정·취소에 연결했다. Ubuntu 24.04의 GTK 내장 입력으로 조합 콜백과 `한` 확정을 검증했다. macOS 15의 숨긴 AppKit 창에서 UTF-16 선택과 범위 교체, 포커스 정리, 후보 위치 계산을 검증했다. Windows 공통 조합, 설치 소비자와 Win32 IME 회귀도 통과했다.
- **미완료 이유.** Linux는 가상 디스플레이의 GTK 내장 입력을 사용했다. macOS는 입력 클라이언트에 테스트 값을 전달했다. 각 데스크톱 입력기의 실제 후보창을 관찰한 결과가 남아 있다.
- **완료 판정.** Linux와 macOS에서 한국어·일본어·중국어 입력기의 조합, 선택, 확정과 포커스 취소를 관찰하고 후보창 위치를 기록한다. [재현 절차](NATIVE_TEXT_INPUT.md#재현) · [자동 검증 결과](../benchmarks/results/phase7/2026-11-25/native-text-bridge-01/summary.json)

<a id="p7-03"></a>
### P7-03 Windows IME 조합

- **끝난 부분.** 조합 미리보기, UTF-16 커서·선택, 확정 한 번과 실행 취소, 취소와 포커스·선택 변경 뒤의 결과 거부를 Settings에 연결했다. 세 언어의 숨긴 창 메시지 fixture, 100%·125%·200% DPI의 후보창 사각형, WARP·물리 GPU의 미리보기 픽셀을 검증했다.
- **미완료 이유.** 자동 실행은 주입한 문자열을 사용했다. 실행 중 로드된 IMM 입력기는 한국어였으며, 세 언어 실제 키 입력과 후보창 표시는 관측 대기 상태다.
- **완료 판정.** 각 언어의 Windows 입력기로 조합·후보 선택·확정·취소를 직접 확인하고, 포커스 이동 및 DPI 변경 뒤 후보창·캐럿 위치를 기록한다. [실기 재현](WINDOWS_IME.md#재현) · [자동 실행 원자료](../benchmarks/results/phase7/2026-11-25/windows-imm32-bridge-01/summary.json)

<a id="p1-07"></a>
### P1-07 최초 설치·학습·구현 계측

- **끝난 부분.** 공통 카운터 과제와 단계별 기록·감사 도구를 구현했다. 네 대상에서 고정 의존성으로 독립 Release 프로젝트를 각각 구성·빌드·실행했고 캐시 기반 리허설의 `install-ready` 4개를 검증했다.
- **완료하지 못한 이유.** 새 과제 본 실험은 착수 전이다. 실제 설치·학습·작성과 창 관찰 기록이 없어 연구용 TTFA·TTFI·TFC는 `null`이다.
- **남은 작업.** 설치 조건과 실행자 환경을 기록하고 빈 프로젝트부터 네 대상의 새 과제를 실행한다. 실제 창 관찰과 최종 소스·빌드 증거를 보존한다.
- **완료 판정.** 사전 시작부터 실제 세 milestone까지의 기록을 검증하고, 설치·학습·구현 시간을 분리해 보고한다. 중단과 결측의 원인도 함께 기록한다.
- **근거.** [과제·시간 경계와 실행 절차](research/FIRST_IMPLEMENTATION_PROTOCOL.md).

<a id="p1-10"></a>
### P1-10 AI·사람군과 순서 편향 통제

- **끝난 부분:** AI 4세션과 사람 경험군별 4명씩의 기준·배정표를 고정했다. 두 과제의 선행 순서를 대상별·위치별로 균형 배정한다. 운영 도구는 격리 소스 준비, 과제 발급, 원인 보고, 빌드·화면 밖 검증, 상태·시간 집계를 지원한다. 네 대상의 운영 파일럿 8슬롯과 실패 2건의 재검증을 마쳤다.
- **완료하지 못한 이유:** 본 실험의 독립 AI 세션과 사람 참여군이 미등록이다. 원인 파악·첫 통과 시간은 발급과 실제 참여를 거쳐야 집계할 수 있다.
- **남은 작업:** 참여자와 도구 조건을 등록해 96슬롯을 배정·실행한다. 중단과 결측을 보존한 뒤 순서와 경험 차이를 분석한다.
- **완료 판정:** 등록한 군과 배정 순서대로 실제 기록이 있고, 누락·실패·경험 차이를 포함한 분석이 있어야 한다.
- **근거:** [독립 참여군 규약](research/COHORT_TRIAL_PROTOCOL.md) · [운영 파일럿 결과](research/COHORT_TRIAL_PILOT_REPORT.md) · [공정성 규약](research/07-FAIRNESS-AND-MEASUREMENT.md) · [P1-08 실행 결과](research/REPEATED_CHANGE_REPORT.md).

<a id="p1-11"></a>
### P1-11 시작·생성·배치·상태 구간 계측

- **끝난 부분.** R1 시작 관찰 40개, R4 화면 밖 프로세스 36개·측정 288개와 어댑터 단계 표식을 검증했다. 격리 데스크톱의 미리보기에서 요청·RGB 준비·GDI 완료 표식을 추가하고 새 프로세스 12개와 48개 원본 RGB·GDI 완료 기록을 확인했다.
- **완료하지 못한 이유.** 격리 데스크톱에서 앱의 GDI 호출을 확인했다. 실제 표시 환경의 창 관찰과 반복 표본이 남아 있다.
- **남은 작업.** 표시 가능한 환경에서 실제 창을 관찰하고 표시 경로의 파일럿과 반복 검증을 실행한다.
- **완료 판정:** 화면 밖과 실제 창 표시 경로의 등록 구간별 원자료·준비 표본·정확성·재계산 가능한 통계를 확보한다.
- **근거.** [격리 GDI 검증](research/RUNTIME_PREVIEW_GDI_REPORT.md) · [화면 밖 단계별 실행 결과](research/RUNTIME_COMPONENT_PHASES_REPORT.md) · [R1 시작 관찰](research/RUNTIME_STARTUP_REPORT.md).

<a id="p1-12"></a>
### P1-12 목록·animation·idle 측정

- **끝난 부분:** R2의 10k/100k 목록 요청 36,000개와 native/custom bounded row를 검증했다. R3 유휴 계측과 pilot-06의 창 12개 검증을 기록했다. ANIM의 60Hz 목표 시각, 연속 스크롤·이동·투명도와 RGB를 24개 새 프로세스에서 검증했다. 준비 2,880개와 측정 14,400개를 분리했다.
- **완료하지 못한 이유:** R3 본 실행은 전경 이탈·중간 종료·gate timeout으로 실패해 세 회차를 갖춘 조합이 0개다. 작업 PC의 전경 환경을 기다린다.
- **남은 작업:** 전경을 유지할 수 있는 구간에서 R3 파일럿을 통과하고 새 ID로 12프로세스·36창 본 실행을 한다.
- **완료 판정:** 전체 상태·관찰 시간·정상 종료가 검증된 본 자료와 목록/ANIM/idle 각각의 통계·지원 차이·결측 사유가 있어야 한다. 과거 부분 성공을 모아 본 실행 완료로 만들지 않는다.
- **환경 대기:** R3에는 약 20분의 전경 유지 구간이 필요하다.
- **근거:** [R2](research/RUNTIME_LIST_REPORT.md) · [ANIM 화면 밖 반복](research/RUNTIME_ANIMATION_REPORT.md) · [R3 실패·재개 조건](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-13"></a>
### P1-13 CPU·GPU·메모리·draw/upload·표시 지연

- **끝난 부분.** OpenGL·프로세스 계측의 24개 묶음·96개 대응 차이, 격리 입력→GDI 전환 36개를 검증했다. D3D12 하드웨어·WARP에서는 어댑터별 Local·NonLocal 예산·사용량 조회 60개와 SDK 할당량을 각각 기록했다.
- **완료하지 못한 이유.** 실제 표시 환경의 반복과 외부 입력→화면 관찰이 남았다. 경쟁 OpenGL 경로의 어댑터별 메모리 지원과 드라이버 내부 전송량은 확인이 필요하다.
- **남은 작업.** 실제 표시 환경에서 입력→GDI를 반복하고 외부 입력→광도 변화를 동기 관찰한다. OpenGL 메모리와 드라이버 내부 전송은 해당 장치에서 얻을 수 있는 지표의 범위를 대조한다.
- **완료 판정:** raw query·지원 상태·환경과 결과가 연결돼야 하고, 동일 의미의 값만 비교한다. 소프트웨어 GPU 값과 필수 관찰의 결측 이유를 기록한다.
- **근거.** [D3D12 메모리 예산](research/D3D12_MEMORY_BUDGET_REPORT.md) · [격리 입력→GDI](research/RUNTIME_PREVIEW_INPUT_REPORT.md) · [화면 밖 계측 결과](research/RUNTIME_OBSERVER_REPORT.md).

<a id="p1-14"></a>
### P1-14 반복 실행·통계 자동 집계

- **끝난 부분.** 기존 8개 보관본과 격리 데스크톱 파일럿 2개를 검증했다. 10개 보관본의 프로세스 기록 320개와 프로세스별 통계 14,036행·반복 통계 4,708행을 재계산했다. 격리 자료의 GDI 단계와 입력 전환은 지표별 표본 수로 남겼다.
- **완료하지 못한 이유:** R3 본 실행의 대상·상태별 3회차와 실제 표시·입력 경로의 반복 표본이 남았다.
- **남은 작업:** 표시·전경 환경을 확보해 R3·표시 경로의 반복 원자료를 수집한다. 새 보관본을 등록하고 원자료와 집계를 다시 대조한다.
- **완료 판정:** 계획된 반복 범위와 원자료·통계가 일치하며, 실제 반복 수와 개별 요청 수를 함께 보존한다.
- **근거:** [통합 재검증](research/RUNTIME_COVERAGE_REPORT.md) · [R2 통계](research/RUNTIME_LIST_REPORT.md) · [R4 반복](research/RUNTIME_COMPONENTS_REPORT.md) · [R3 실패와 재개](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-15"></a>
### P1-15 비교 결과·설계 가설 종합

- **끝난 부분.** P1-08~14의 자동 변경·진단과 네이티브 런타임의 비교 범위를 대조했다. G1의 네 가설에 P2 후보 실험의 지지 근거·반례와 다음 설계 확인 조건을 연결했다. 기존 반복 집계의 오프라인 감사를 통과했다.
- **완료하지 못한 이유.** 최초 설치·구현 시간과 독립 참가자 본 실험이 비어 있다. R3 본 실행은 3회차를 채운 조건이 없고 실제 창 표시와 외부 입력→표시 표본도 없다.
- **남은 작업.** 새 초기 과제, 독립 참여군과 표시 환경에서 자료를 수집한 후 비교 가능 구간·제외 사유와 가설별 결론을 갱신한다.
- **완료 판정.** 최신 근거·기능과 경로 차이·결측·불확실성을 연결한 최종 비교 결론이 있어야 한다. G1은 독립 후보 실험 착수 판정이다.
- **근거.** [중간 종합과 재개 조건](research/PHASE1_SYNTHESIS_REPORT.md) · [G1 검토](research/PHASE1_REPORT.md).

<a id="phase4-entry"></a>
## Phase 4 착수 승인과 G3 잔여 조건

2026-11-24 사용자 지시에 따라 기준선 문서와 검증 인덱스를 Phase 4의 초기 구현 기준으로 승인하고 P3-08을 완료 처리했다. 이 결정으로 착수 선행 승인 대기가 해제됐다.

G3 기술 판정은 **BLOCKED**다. 제품 GPU·다중 창 수명, 배포 ABI, 라이브 IME·보조기기·표시, 통합 부하 계측, 독립 작업자·IDE·상주 Preview를 게이트별로 검증해야 한다. P1의 참여자·표시·계측 작업은 해당 완료 조건까지 진행중으로 유지한다.

[G2 판정](research/G2_REVIEW.md) · [비교·평가·품질 게이트](research/PHASE3_ASSESSMENT.md) · [ADR](adr/README.md) · [기준선과 게이트별 결측](PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)

<a id="not-started"></a>
## 미진행7개 — 착수하지 않은 이유

각 작업의 고유한 구현 부족·다음 행동은 [로드맵의 사유 컬럼](ROADMAP.md)에 적었다. 공통 선행 조건은 다음과 같다.

| 작업 | 선행 조건과 현재 이유 |
|---|---|
| P9-07, P10-08 | 공유 스키마·IR·AOT 후보, VS Code 언어 서비스와 Designer를 검증했다. 확장 소비자와 플랫폼별 배포 검증이 필요하다. [버전과 선행 조건](ROADMAP.md#p3-언어-보완과-후속-구현) |
| P10-03~07 | Windows 기준선은 P10-01 진행중, P10-02 후보 평가 완료다. 안정 API·출시 범위가 없음. Research install/helper·SDK pin 정책은 제품 배포/성능/장시간 gate 완료를 뜻하지 않음 |

선행 gate 대기는 환경 오류나 사용자 승인 대기와 다르다. 독립 위험 실험은 진행할 수 있지만,
그것으로 아직 선택되지 않은 제품 설계의 전체 구현 상태를 바꾸지 않는다.

<a id="completed"></a>
## 완료85개 — 어디까지 완료인가

<a id="p10-02-active"></a>
<a id="p10-02-completed"></a>
### P10-02 제품 최적화 — 완료(Windows 평가 범위)

- **끝난 부분.** Source-over 합성 타깃 3개·64MiB 재사용 후보를 구현했다. WARP·GTX correctness 및 8쌍 Settings A/B 정책 5/5 통과 후 opt-in 채택했다. 4/4쌍에서 recording/CPU P50 개선; GTX recording 53.50~55.11%, CPU 38.07~39.57%, 추가 native allocation 3.19MiB. Media/Game은 직접 합성 no-op 대조로 보존했다. Release 115/115·집중 11/11·설치 소비자 6/6·ASan 11/11 통과. [실행과 사전 채택 정책](COMPOSITION_TARGET_REUSE.md)
- **두 번째 후보.** Upload Buffer의 fence/예약·16개/16MiB 한도·복구를 구현했다. 20쌍·9,280 Present·550,732,480픽셀의 완료 pair, 실제 staging 수와 memory 비용을 대조했다. Settings·Game opt-in 채택, Media 핸들 검사 미완료. Settings GTX upload P50 96.70~96.92%·CPU P50 14.08~16.82% 개선. ASan 12/12·설치 소비자 6/6·Release 115/116(GXML IR timeout, 독립 진단 1/1 통과/원래 실패 보존). [비교·원자료·회귀](UPLOAD_BUFFER_REUSE.md)
- **GUI handle 분리 진단.** 제품 8건 중 USER 변동 실패 6건(WARP 7→6, GTX 8→9); GDI 및 관측 3개 HWND 동일. 디코더만의 독립 2건 중 1건에서 USER 4→3 재현, 두 건 worker join 후 시작 전 2개로 복귀; 882 decoded frames·3,069,440 검증 픽셀. [원인 분리](MEDIA_GUI_HANDLE_DIAGNOSTIC.md)
- **세 번째 후보.** Command List 1개 fence 기반 reuse 및 timing/resize/recovery 계약을 구현했다. 16쌍·7,680 Present·423,905,280픽셀 평가. Settings GTX steady record 50.06% 개선이나 popup 기준 미달·WARP CPU 후퇴, Game GTX record 43.79%·CPU 34.06% 개선이나 WARP 전체 CPU +23.57% 증가로 모두 미채택. Release 118/118·설치 6/6·ASan 14/14 통과. [비교·원자료](COMMAND_LIST_REUSE.md)
- **최종 세 후보.** Clipped glyph batching은 독립 draw 193→2이나 GTX CPU 미달; prepared geometry Settings GTX 준비 97.75~98.28% 감소·CPU 10.63~13.88% 감소로 채택(Game 미채택); Settings layout는 단계 개선에도 전체 CPU 비용 기준 미달. 24쌍·9,600 Present·659,527,680픽셀. Release 120/120·ASan 16/16·설치 6/6. [상세](PREPARATION_OPTIMIZATION.md)
- **완료 판정.** 6개 후보의 전/후 비교 및 실패/미채택 결정 완료. 총 본 68쌍·28,480 Present·1,869,787,840픽셀. Media strict gate/타 플랫폼 및 제품 출시 수용은 여전히 별도 과제다. [최종 완료](P10_02_COMPLETION.md)


| 작업 | 완료 근거 | 포함하지 않는 범위 |
|---|---|---|
| <a id="p9-05"></a>P9-05 | [Graph·3D Viewport](GAME_EDITOR.md#p9-05-node-graph와-3d-viewport). 10,000개 노드·19,800개 연결의 1,024개 구간을 대조했다. WARP·GTX 1660 SUPER에서 실제 D32 깊이 순서, 피킹·카메라와 Graph 입력 분리, 리사이즈·분리 창 티켓 수명을 검증했다. | 정형 그래프와 씬 큐브 메시의 Windows 데모다. 임의 그래프 편집·실제 자산 메시·장시간 통합 부하 검증은 후속 범위다. |
| <a id="p9-04"></a>P9-04 | [독립 Game Editor](GAME_EDITOR.md). 5개 Dock 패널에서 선택, 좌표·가시성, 자산 적용·생성, 순환 거부, 삭제와 Console 개정 동기화를 검증했다. 가상 계층 8,194개 엔티티와 2,048개 구간, 숨긴 실제 Win32 창의 125%·200% DPI와 분리 Inspector를 확인했다. | Scene은 2D 도식이다. Node Graph와 실제 GPU 3D Viewport는 P9-05, 전문 앱 장시간 통합은 P9-06이다. |
| <a id="p9-03"></a>P9-03 | [실제 Media Preview](MEDIA_EDITOR.md#p9-03-실제-비디오-preview). H.264 파일을 디코딩해 동일 D3D12 큐에서 RGBA8을 올리고 자식 HWND에 합성했다. WARP·GTX 1660 SUPER에서 픽셀, 최신 스크럽, 역순 회수, 표면 교체와 종료를 검증했다. | Windows SDR 스크럽과 숨긴 HWND의 스왑체인 범위다. Audio는 모의 상태이며 실시간 재생, 화면 표시 관찰과 장시간 통합 수용은 후속 범위다. |
| <a id="p9-02"></a>P9-02 | [Media Editor](MEDIA_EDITOR.md). 6개 Dock 패널에 라이브러리·Inspector·효과·오디오 상태와 타임라인을 연결했다. 10만 클립과 일괄 이동 12,500개, 타임라인 조회 2,048개를 기준 모델과 대조했다. 실제 숨긴 Win32 창에서 입력·픽셀과 분리 창의 배치를 검증했다. | Preview와 오디오 미터는 샘플 상태를 사용한다. 실제 디코딩·GPU 텍스처는 P9-03, 장시간 통합 부하는 P9-06 범위다. |
| <a id="p9-01"></a>P9-01 | [Dock API와 독립 데모](DOCKING.md). 가로·세로 분할, 탭·포커스, 분리 창·재도킹과 손상 파일 거부를 검증했다. 숨긴 실제 Win32 창에 96·120·192 DPI 메시지를 보냈고, 설치 Core를 링크한 독립 데모도 실행했다. | 물리 모니터 이동과 사용자의 직접 마우스 캡처 관찰은 P7-06에 남아 있다. |
| <a id="p8-08"></a>P8-08 | [Designer와 Preview](GXML_DESIGNER.md). 실제 VS Code 1.147.0의 10개 노드와 Core Canvas에서 선택, 주석을 보존하는 GXML·GCSS 부분 편집, Undo/Redo, 잘못된 소스·렌더러 오류에서의 픽셀 유지와 복구를 검증했다. | Windows VS Code와 단일 Core Canvas 범위다. 드래그 배치, 실제 앱 데이터 및 GPU Preview는 후속이다. |
| <a id="p8-07"></a>P8-07 | [GXML·GCSS 언어 서비스](GXML_LANGUAGE_SERVICE.md). 공유 스키마·컴파일러와 IR 원본 범위를 LSP에 연결했다. Windows Release 80/80, LSP 계약 9개와 실제 VS Code 1.147.0의 정의 이동·저장 전 진단·외부 파일 감시 통과. | 시각 편집과 상주 Preview는 P8-08, 다른 편집기 및 플랫폼은 후속 범위다. |
| <a id="p5-09"></a>P5-09 | [AOT·배포 후보](GXML_AOT_DEPLOYMENT.md). C++·Binary UI·Bytecode·Hybrid의 10개·500개 노드 7프레임을 대조하고 설치 Core의 독립 빌드·로드·실행 비용을 측정했다. 손상 파일, 토폴로지 불일치, 캐시 복구와 증분 재생성을 검증했다. | Windows x64 Core·Mock의 0.3 후보 비교다. 제품 규모·플랫폼 지원 및 배포 기본 선택은 후속이다. |
| <a id="p5-08"></a>P5-08 | [제품 IR과 검증 로더](GXML_DOCUMENT_IR.md). 버전·해시·타입·참조·원본 범위 검증과 Settings의 IR·생성 C++·직접 C++ 7개 프레임을 대조했다. Windows Release 78/78, ASan 6/6, 설치 Core 2/2 통과. | 0.3 Core 문서 후보와 Mock 출력 범위다. AOT 비용 비교와 GCSS Graphics의 백엔드별 검증은 후속이다. |
| <a id="p4-09"></a>P4-09 | [공통 문서와 GCSS Core](GXML_CORE_DOCUMENT.md). 템플릿·바인딩·리소스와 실제 포커스·비활성·누름을 포함한 Settings 7개 프레임의 배치와 DisplayList가 C++ 작성 경로와 일치했다. Windows Release 77/77, ASan 5/5, 설치 Core 1/1 통과. | Core 0.2 흐름 문서와 Mock 출력 범위다. 제품 IR 로더는 P5-08에서 검증했다. |
| <a id="p4-08"></a>P4-08 | [GXML 등록 스키마](GXML_SCHEMA.md). 12개 등록 타입, 중첩·슬롯·이름공간·입력 한도, 참조 타입과 세 종류 순환을 검증했다. 기존 Settings의 소스 맵과 AOT·Preview 각각 5개 프레임이 기준과 일치했다. | 0.2 문서 실행은 P4-09에서 검증했다. |
| <a id="p8-06"></a>P8-06 | [카운터 스냅샷 실습](SNAPSHOT_LEARNING.md). 설치 Core 독립 빌드, 두 실행과 기준 비교, 첫 불일치 진단, 실제 캡션 수정·검증·복구 4회를 기록했다. | GPU 픽셀 회귀와 사람의 학습·수정 시간은 별도 실험 범위다. |
| <a id="p8-05"></a>P8-05 | [테마 편집기](THEME_EDITOR.md). F9 토큰 편집을 실제 Settings에 적용하며 오류 필드, 상태와 마지막 정상 픽셀 보존, 입력 수정과 초기화를 검증했다. | GCSS 파일 감시·언어 서비스는 P8-07에 속한다. |
| <a id="p8-04"></a>P8-04 | [프레임 프로파일러](FRAME_PROFILER.md). Win32 Settings에서 레이아웃 재사용, CPU 단계, 업로드, 펜스 완료 후 GPU 패스를 확인했다. WARP·GTX 864프레임의 계측 비용 기록과 동일 픽셀 검사를 보존했다. | Vulkan·Metal과 실제 디스플레이 지연은 별도 검증 범위다. |
| <a id="p8-03"></a>P8-03 | [바인딩 인스펙터](BINDING_INSPECTOR.md). Core·설치 예제·Win32 Settings에서 실제 의존 관계와 구독 세대를 추적한다. 누락된 활성 구독, 복구 후 알림, 해제된 약한 참조를 재현했다. | 상주 Designer 및 언어 도구 연동은 후속 항목에서 검증한다. |
| <a id="p8-02"></a>P8-02 | [레이아웃 디버거](LAYOUT_DEBUGGER.md). 선택한 노드의 부모 제약과 최종 크기, 잘못된 스타일의 세대, 프레임 재사용과 intrinsic 캐시 원인을 실제 측정에서 검증했다. | 프레임 단계별 비용은 P8-04에서 검증했다. 상주 Designer 연동은 후속이다. |
| <a id="p8-01"></a>P8-01 | [컴포넌트 인스펙터](COMPONENT_INSPECTOR.md). Core 콘솔과 Win32 Settings 패널에서 실제 계층과 선택, 배치·히트 영역, 제거 및 새 세대 재삽입을 검증했다. | 제약·캐시 진단은 P8-02, 바인딩 검사는 P8-03에서 검증했다. |
| P0-01~09 | 조사·보호 경계·fixture·계측 규약·SDK 제한 probe와 [G0 검토](research/PHASE0_REPORT.md) | 제품 UI/GPU·플랫폼 기능·최종 설계 승인 |
| P1-01~06 | 네 경쟁 대상 설치/공통 Settings·Dashboard·고정 Editor·시각 기준·M1 과제의 제한 범위 검증 | 전체 native 기능·OS IME/a11y·docking·생산성 순위·모든 runtime 측정 |
| P1-08 | [16회 변경·원인을 가린 자동 진단·복구 및 diff·빌드·화면 밖 검증](research/REPEATED_CHANGE_REPORT.md) | 독립 작성자의 TTM, 사람군의 블라인드 TTD, 실제 표시 지연 |
| P1-09 | [네 대상의 수동 작성 범위·기술·M1 diff·오류 위치·복구](research/COMPLEXITY_DIAGNOSTICS_REPORT.md) | 사람군 블라인드 TTD·전체 앱 복잡도 |
| P2-01~05 | 공통 headless 계약과 Builder/DSL/Hybrid 기준 과제, DSL AOT 제한 검증·진단·증분 계약 | 제품 Core·일반 local state·전체 State/Layout/Rendering 비교 |
| P2-06 | [retained/immediate 구조, 마운트·구독·비동기 효과·비용](research/LIFECYCLE_STUDY_REPORT.md) · 작성 후보 중첩6경로 456Frame | 제품 Core 통합, 실제 화면·GPU·전체 효과 실행 정책 |
| P2-07 | [4개 상태 모델의 의존성·알림·구독·작업자 FIFO·비용](research/STATE_MODEL_REPORT.md) | 최종 상태 API 선택, 실제 UI·사용자 지연, 일반 컴포넌트 효과 |
| P2-08 | [Flex·양축 제약·실제 글꼴·증분 캐시](research/FLEX_LAYOUT_REPORT.md) | 플랫폼 공통 글꼴·제품 레이아웃 API |
| P2-09 | [네 렌더링 구조·정렬 배치·dirty replay·복구](research/RENDERING_STRUCTURE_REPORT.md) | GPU 제출·제품 렌더러 통합 |
| P2-10 | [공통 입력·IME 수명·Windows User32 및 UI Automation](research/PLATFORM_INPUT_REPORT.md) | 실제 사용자 IME 세션·후보창·TSF·스크린 리더·다른 OS 및 제품 통합 |
| P2-11 | [GraphicsSDK D3D12 geometry·텍스트·이미지, 펜스와 WARP 복구](research/SDK_RENDERER_REPORT.md) | 제품 renderer·swapchain·외부 viewport·다른 backend |
| P2-12 | [후보 정확성·비용·같은 변경 연구 비교](research/P2_12_COMPARISON_REPORT.md), 중첩6경로/순수 layout/C2와 source별 최종 감사 | G2/제품 Core·일반 State/Layout/Rendering/Platform 전체, GPU·독립 사람군/blind TTD |
| <a id="p3-01"></a>P3-01 | [A~G 공통 실행](research/PHASE3_AUTHORING_MATRIX.md). 중첩 Editor 147프레임, Settings·Dashboard 342프레임, 오류 거부 25건, Release CTest 15개를 검증했다. | 독립 작성자 비용, 제품 API 채택, 전체 후보 평가 순위와 G3 승인 |
| <a id="p3-02"></a>P3-02 | [정량·정성 증거 평가](research/PHASE3_EVIDENCE_ASSESSMENT.md). 공통 API 검사, CPU 갱신 8,960표본, 결측 네 축, 후보별 판단 근거와 Release CTest 10개를 기록했다. | 독립 작성자·제품 작업 부하 측정, 종합 순위, P3-05 최종 선택과 G3 승인 |
| <a id="p3-03"></a>P3-03 | [가중치 민감도 분석](research/PHASE3_WEIGHT_SENSITIVITY.md). 31개 시나리오·651건 경계·프로세스 편차와 공통 결측 처리를 검증했다. Release CTest 11개가 통과했다. | 전체 순위, Designer 단독 영향의 실측, P3-05 최종 선택과 G3 승인 |
| <a id="p3-04"></a>P3-04 | [품질 게이트 심사](research/PHASE3_QUALITY_GATES.md). 23개 기준을 검토했다. 수명 롤백 결함을 수정했고 Release CTest 15개와 최종 검사 25개가 통과했다. | 네 제품 통합 게이트는 BLOCKED. 선택 Core·제품 Editor·대형 성능·IDE와 G3 승인이 남았다. |
| <a id="p3-05"></a>P3-05 | [ADR 0001~0006 설계 결정](adr/README.md). 두 작성 방식과 공통 문서, 수명·상태·레이아웃·렌더링·스타일의 선택 및 재검토 조건을 기록했다. | 선택 API 실행, 제품 품질 게이트와 최종 기준선 수용. |
| <a id="p3-06"></a>P3-06 | [ADR 0007~0009 설계 결정](adr/README.md) · [실행 검증](research/PHASE3_PLATFORM_TOOLING_ADRS.md). Release CTest 10개, 격리 입력 13건, D3D12 offscreen 25프레임이 통과했다. | 실제 IME·접근성·표시·다른 OS, 제품 Designer·IDE·상주 Preview, 선택 XML/CSS 배포 AOT 및 최종 기준선 수용. |
| <a id="p3-07"></a>P3-07 | [선택 API 최소 예제와 사용성 검토](research/PHASE3_SELECTED_API.md). 세 화면의 두 작성 경로 136프레임, 진단·Designer·증분 빌드, D3D12 Viewport 10단계와 CTest 17개를 검증했다. | 실제 IDE, 일반 Designer·멀티윈도우 도킹, 외부 GPU 자원 공유·표시, 라이브 IME·보조기기와 최종 기준선 수용. |
| <a id="p3-08"></a>P3-08 | [설계 기준선](PHASE3_DESIGN_BASELINE_DRAFT.md)과 검증 인덱스 작성, [Phase 4 착수 승인](#phase4-entry) 완료. | G3 기술 수용과 미실행 연구 검증. |
| <a id="p3-09"></a>P3-09 | [통합 수명·실패 복구](research/PHASE3_INTEGRATED_LIFETIME.md). 두 작성 경로의 24프레임, 실패 롤백·재진입·이전 메시지 거부·종료를 확인했다. Release CTest 16개와 ASan CTest 1개를 통과했다. | 범용 제품 Core 설치·ABI, 제품 수준 동시성, 실제 창과 GPU 자원 수명, G3 승인. |
| P3-10~15 | [GXML·GCSS 작성 방향과 규격 초안](#gxml-gcss), 공통 컴파일러·IR·도구 설계, Windows Release·ASan Settings 최소 실행, 버전·로드맵·인수인계. | 전체 스키마·제품 컴파일러 포맷, Binary/Bytecode/Hybrid 실측, Designer/LSP·실제 플랫폼 및 G3 승인. |
| <a id="p4-01"></a>P4-01 | [공개 Core 0.0.1 계약](CORE_API.md). SDK 없는 빌드, 오류·할당과 해제, Release 8개·ASan 1개, 옮긴 설치 경로의 소비자와 Research 회귀를 검증했다. | 컴포넌트 수명, UI 기능, GPU·플랫폼 통합, 배포 ABI. |
| <a id="p4-02"></a>P4-02 | [Core 컴포넌트 트리](CORE_API.md#컴포넌트-트리와-수명). 부모 관계·형제 순서·가시성·세대 무효화, 제거 콜백 중 재진입과 소유자 파괴, 할당 실패 롤백·종료를 검증했다. | 상태·구독과 작업자 전달, 이벤트·배치·GPU와 다중 호스트. |
| <a id="p4-03"></a>P4-03 | [Core 상태 계약](CORE_API.md#state-store). 다중 필드 원자 게시, 계산 의존성 교체와 순환 롤백, 세대 기반 구독 해제, 실제 작업자의 FIFO·재진입·종료를 검증했다. | 입력 dispatcher, 제품 GXML 바인딩, 장시간 통합 부하. |
| <a id="p4-04"></a>P4-04 | [Core 입력 dispatcher](CORE_API.md#input-dispatcher). capture/target/bubble, 포커스 순환, 포인터별 캡처와 취소, 단축키, 제거·숨김·콜백 중 종료를 검증했다. | 제품 OS 이벤트·hit-test 연결, 실제 IME·접근성, 다중 창. |
| <a id="p4-05"></a>P4-05 | [Core 기본 레이아웃](CORE_API.md#layout). Row/Column·축 제약·내용 측정, 크기 변경·숨김·재삽입·재정렬, overflow·조상 경계 hit-test를 검증했다. | 제품 Flex/Grid, 증분 캐시, 플랫폼 글꼴 수용. |
| <a id="p4-06"></a>P4-06 | [Core 렌더 기록](CORE_API.md#rendering). 도형·UTF-8 텍스트·중첩 클립 순서, 동일 입력 재현, 잘못된 명령 후 직전 기록 보존을 검증했다. | 실제 글꼴 셰이핑·픽셀 출력, GPU 어댑터·부분 갱신, headless 제품 예제. |
| <a id="p4-07"></a>P4-07 | [Hello World·Settings](CORE_API.md#headless-examples)와 **G4 PASS**. 두 headless 스냅샷, 유효·무효 입력, 64회씩 반복 마운트·이전 세대 거부·종료, 독립 설치 소비자를 검증했다. | 실제 창과 IME·접근성, GPU 픽셀 출력, 영구 설정 저장과 제품 UI 전체. |
| <a id="p5-01"></a>P5-01 | [제품 GraphicsSDK 어댑터](SDK_RENDERER.md). D3D12 장치·기능 협상, WARP와 하드웨어 각 652픽셀 및 하드웨어 validation 465픽셀 일치, validation 오류 0건. 명시적 Mock 대체, SDK 변경·호환성 모드 거부와 Core 독립 설치를 검증했다. | 일반 인덱스 geometry·텍스처, 반투명·텍스트, swapchain·실제 창 표시, 장치 손실 복구, Vulkan·Metal. |
| <a id="p5-02"></a>P5-02 | [인덱스 지오메트리·RGBA8 텍스처](SDK_RENDERER.md#p5-02-검증). WARP·하드웨어·validation 각 712 신규 픽셀, 기존 사각형 일치, 입력 경계 18개 거부, validation 오류 0건. ASan Mock·WARP와 SDK 없는 Core 소비자 통과. | source-over·DPI 클립, 글리프, 자원 캐시와 성능, 실제 표시·복구, Vulkan·Metal. |
| <a id="p5-03"></a>P5-03 | [GPU 합성·DPI](SDK_RENDERER.md#p5-03-검증). WARP·하드웨어·validation의 1,004픽셀씩 비교, 최대 채널 차 1, validation 오류 0건. 1,024겹 최소 양의 알파에서 기준 250에 대해 WARP 251, 하드웨어 250. | 글리프·경로 클립, 합성 비용·최적화, 실제 표시·복구, Vulkan·Metal. |
| <a id="p5-04"></a>P5-04 | [DirectWrite 글리프 아틀라스](SDK_RENDERER.md#p5-04-검증). WARP·하드웨어·validation의 기준 2,688픽셀씩 일치. 한글 대체, 누락 표시, COLR v0 6레이어, 글리프 170개·3페이지 확장, GPU 재사용과 초기화를 검증했다. | SVG·비트맵·COLRv1, 가장자리 안티앨리어싱, 편집·IME, 부분 업로드와 렌더 비용 최적화. |
| <a id="p5-05"></a>P5-05 | [배치와 프레임 재사용](SDK_RENDERER.md#p5-05-검증). WARP·GTX에서 8,183,808픽셀 완전 일치, 다시 그린 프레임 드로우 37→2회, 반복 프레임 제출·업로드·readback 0. 캐시 경계 14개와 하드웨어 validation 오류 0을 확인했다. | 부분 화면 갱신·부분 아틀라스 업로드, GPU timestamp·실제 표시 지연, 장치·대상 수명 전환. |
| <a id="p5-06"></a>P5-06 | [프레임 수명 검증](SDK_RENDERER.md#p5-06-검증). 큐 티켓 4개·역순 완료·시간 초과 재시도, 숨긴 Win32 리사이즈·표면 티켓 무효화, WARP 2회·GTX 1회 복구와 종료 자원 0을 확인했다. | 실제 표시, 외부 Viewport 공유, 비정상 창 상태의 추가 전환과 Vulkan·Metal. |
| <a id="p5-07"></a>P5-07 | 2026-11-25 사용자가 Win32 데스크톱 표시를 직접 확인해 통과로 판정했다. WARP·GTX 1660 SUPER에서 Settings 도형·글리프·클립, 같은 GPU 큐의 Viewport, 업로드·자원 소유권·리사이즈·복구와 CPU·GPU 구간을 검증했다. Windows D3D12 범위에서 **G5 PASS**. [표시·계측 계약](SDK_RENDERER.md#win32-settings와-viewport) · [자동 실행 원자료](../benchmarks/results/phase5/2026-11-25/sdk-presentation-01/summary.json) | 자동 표시 지연은 `null`. 다른 장치·큐의 공유와 Vulkan·Metal은 별도 검증 범위. |
| <a id="p6-01"></a>P6-01 | [Core 레이아웃](CORE_API.md#layout). Flex 주축 배분·최소/최대·중첩 재측정·overflow, 균등 열 Grid, 부분 intrinsic 무효화 및 전체 재측정과 같은 박스를 검증했다. Release 45개, ASan 2개, 설치 소비자·예제 4개가 통과했다. [Grid 원자료](../benchmarks/results/phase6/2026-11-25/core-grid-intrinsic-cache-01/summary.json) · [Flex 원자료](../benchmarks/results/phase6/2026-11-25/core-flex-layout-01/summary.json) | 실제 GPU 시각, 플랫폼 글꼴·DPI 수용. |
| <a id="p6-02"></a>P6-02 | [Core 테마·스타일](CORE_API.md#style). 토큰과 역할·클래스·상태·인스턴스 우선순위, 폭 경계, 속성별 무효화 및 잘못된 테마 게시 시 이전 프레임 보존을 검증했다. Settings의 화면 밖 렌더와 설치 소비자에서도 확인했다. [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-theme-style-01/summary.json) | GCSS 제품 연결, 상속·의미 속성, 데스크톱 표시 관측. |
| <a id="p6-03"></a>P6-03 | [기본 입력 컴포넌트](CORE_API.md#controls). Text·Button·Toggle과 Slider의 드래그·단계, ComboBox의 선택·취소, TextInput의 UTF-8 확정 및 포커스 세션 검증을 Settings에서 확인했다. [기반 실행 원자료](../benchmarks/results/phase6/2026-11-25/core-text-button-toggle-01/summary.json) · [값 입력 검증](../benchmarks/results/phase6/2026-11-25/core-value-controls-01/summary.json) | 캐럿·선택·클립보드·undo, 실제 IME와 표시 수용. |
| <a id="p6-04"></a>P6-04 | [ScrollView·ListView](CORE_API.md#scroll). 두 축 스크롤, 고정 높이 목록과 클립, 삽입·재정렬·삭제 뒤 키 기반 선택을 검증했다. 1만·10만 항목에서 각각 257프레임, 프레임당 최대 7행과 14개 그리기 명령을 확인했다. [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-virtual-list-01/summary.json) | 가변 높이 행, 실제 창의 스크롤 표시와 지연. |
| <a id="p6-05"></a>P6-05 | [TableView·TreeView](CORE_API.md#data-views). 정렬·필터·펼치기, 두 축 셀 클립, 키 기반 선택과 잘못된 모델의 거부를 검증했다. 1만·10만 항목에서 뷰마다 33프레임씩 확인했고 모두 최대 7행을 그렸다. [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-table-tree-01/summary.json) | 실제 창에서의 조작·표시, 열 헤더와 셀 편집, 가변 높이 행. |
| <a id="p6-06"></a>P6-06 | [표현 효과·애니메이션](CORE_API.md#visual-effects). 클립·순서·재생·재시작·취소를 검증했다. WARP, 물리 D3D12 GPU, validation에서 각 2,420픽셀을 확인했다. 채널 최대 편차는 1이고 validation 오류는 0건이었다. CPU 기록·Mock 재생 비용과 유휴 재기록 0회를 보존했다. [실행 원자료](../benchmarks/results/phase6/2026-11-25/core-visual-animation-01/summary.json) | 실제 창 표시 지연·GPU 시간, 회전과 별도 레이어 합성. |
| <a id="p6-07"></a>P6-07 | [공통 화면·M1](CORE_API.md#common-screens) **G6 PASS**. Settings 이벤트 8개, Dashboard의 기본·M1 가상 목록(10만 항목에서 10행), Editor 저장 3회·드롭 2회와 Inspector 업데이트, Latency 24→42ms를 검증했다. WARP·물리 GPU validation에서 각 19프레임과 색상 표본 32개를 확인했다. [캡처·원자료](../benchmarks/results/phase6/2026-11-25/core-common-screens-01/summary.json) | 실제 OS 입력·창 표시·IME·저장 지속성, Editor의 실제 GPU Viewport와 도킹, M1 작성 시간. |
| <a id="p7-01"></a>P7-01 | [텍스트 처리 기준](TEXT_PIPELINE.md). Core API는 원문 바이트의 스칼라·그래핌 경계를 분리하고 공식 766개를 통과했다. DirectWrite에서 폴백·RTL·클러스터 9개 사례를 관측했다. HarfBuzz 7회·FreeType 3개 래스터 결과와 설치 Unicode 라이선스를 확인했다. [실행 원자료](../benchmarks/results/phase7/2026-11-25/core-text-pipeline-01/summary.json) | 캐럿·선택·클립보드·undo, 실제 IME, 다른 OS의 shaping·글꼴 대체 통합. |
| <a id="p7-02"></a>P7-02 | [TextInput 편집](CORE_API.md#text-editing). 그래핌 캐럿·선택, 삭제·교체·클립보드, 32단계 undo/redo, 응용 검증 실패와 이전 포커스 세션 거부를 확인했다. WARP와 물리 GPU에서 DPI 125%의 그래핌 히트 145지점, 캐럿·선택의 D3D12 픽셀 클립을 각각 검증했다. [실행 원자료](../benchmarks/results/phase7/2026-11-25/core-text-editing-01/summary.json) | 실제 OS 클립보드 상호 운용, IME 조합·후보창, 양방향 텍스트의 시각적 좌우 키 이동. |

<a id="gxml-gcss"></a>
### GXML·GCSS 기능별 체크

| ID | 기능 | 설계 | 구현 | 테스트 | 문서 | 최종 상태 |
|---|---|---|---|---|---|---|
| GXML-001 | XML 파싱·이름공간·입력 제한 | 완료 · 0.2 등록 검증 | 등록 타입 및 슬롯 | 0.2 Windows Release·ASan, 기존 0.1 Windows·Linux·macOS headless CI | [GXML 등록 스키마](GXML_SCHEMA.md) | 흐름 문서의 Core 실행은 P4-09에서 검증 |
| GXML-002 | 바인딩·등록 명령·컴포넌트 | 완료 · 0.3 Core 문서 후보 | Component/Template, 타입 필드·명령 연결, 파일 로더 | Settings OneWay·TwoWay·Save 및 인스턴스 ID를 세 실행 경로에서 검증 | [공통 문서](GXML_CORE_DOCUMENT.md) · [제품 IR](GXML_DOCUMENT_IR.md) | AOT 출력과 비용 비교는 P5-09 범위 |
| GCSS-001 | Core 선택자와 cascade | 완료 · 0.2 Core | 선택·특이도·상속, 타입 토큰·리소스 | 7개 C++ 동등 프레임과 잘못된 규칙의 출력 보존 검증 | [GCSS 규격](GCSS_SPEC.md) | Graphics·Game 확장과 플랫폼별 수용은 후속 |
| GCSS-002 | Native·Graphics·Game | 진행 중 · 확장 초안 | Core TextBox·Button의 포커스·활성·눌림 연결 | Settings의 상태 전환 검증 | [네 계층](GCSS_SPEC.md) | 플랫폼 전용 Native 규칙, Graphics·Game 수용 검증 대기 |
| GXMLC-001 | 공통 IR·AOT·원본 맵 | 완료 · 0.3 후보 비교 | C++·Binary UI·Bytecode·Hybrid와 캐시 | 10개·500개 노드 출력 및 Windows 설치 Core 비용 검증 | [AOT·배포](GXML_AOT_DEPLOYMENT.md) | IDE 사용과 제품 포맷·플랫폼 수용은 후속 |
| TOOLS-001 | Designer·LSP·Sandbox 소비 | 진행 중 · VS Code 시각 편집 | 스키마·IR 원본 위치와 Designer | 저장 전 진단·부분 편집·Canvas·복구 검증 | [Designer](GXML_DESIGNER.md) | 다른 편집기와 Sandbox 소비 검증 필요 |

완료한 작은 과제가 많아져도 상위 비교·제품 gate의 필수 근거가 부족하면 그 상위 작업은 계속 진행중이다.
한편 완료 범위 밖의 후속 기능 때문에 이미 통과한 고정 과제를 다시 미완료로 바꾸지는 않는다.

<a id="p1-08"></a>
### P1-08 변경·버그 수정·재사용 계측 완료

- **완료 범위.** 카드 라벨의 공통 변경을 기준선에서 네 대상·네 라운드로 실행했다. 대상이 나타나는 위치와 방향 있는 이웃 조합을 균형 있게 배치했다.
- **완료 근거.** 16회 실제 오류 검출·자동 진단·복구와 원본 복귀를 검증했다. 실패 후보 10개를 원자료에 보존했다. CTest 135개·Python 448개를 통과했다.
- **적용 범위.** 자동 변경·진단 경과와 화면 밖 미리보기를 계측했다. 사람·독립 AI 계측은 P1-10에 기록한다.
- [실행 규약](research/REPEATED_CHANGE_PROTOCOL.md) · [비교 결과와 원자료](research/REPEATED_CHANGE_REPORT.md).

<a id="p1-09"></a>
### P1-09 코드 복잡도·진단 품질 비교 완료

- **완료 범위.** 공통 MetricCard와 Latency 값 전달 경로에서 수동 코드 행·어휘·등록 기술을 비교했다. 생성·외부 소스와 공통 관찰기는 집계 범위에서 제외했고, 실제 M1 diff와 당시 journal을 대조했다.
- **완료 근거.** 네 진단 도구의 두 오류 모두 실제 수정 파일과 행을 보고했고 정상 소스를 복구한 뒤 재검증했다. D1 동작 오류의 기존 기록 4개도 확인했다. CTest 134개와 Python 439개를 통과했다.
- **적용 범위.** 등록된 기능과 진단 사례의 비교다. 원인을 가린 사람의 진단 시간, 반복 생산성, 전체 앱 복잡도는 후속에서 확인한다.
- [검증 규약](research/COMPLEXITY_DIAGNOSTICS_PROTOCOL.md) · [보고서와 원시 기록](research/COMPLEXITY_DIAGNOSTICS_REPORT.md).

<a id="p2-06"></a>
### P2-06 컴포넌트 상태·수명 완료

- **완료 범위.** 작성 후보의 중첩6경로/456Frame 이후, 공통 소유자·형식과 키 기반 신원·자동 상태·마운트·구독·비동기 효과를 두 구조에 적용했다. 32·128·512개 카드의 17개 이벤트에서 상태·정렬·가시성·세대와 예외 복구를 독립 기준으로 검증했다.
- **완료 근거.** 작업자 FIFO, 취소, 중복·이전 세대·다른 소유자 완료 거부, 구독 해제와 소유자 소멸을 재현했다. 계수 6개·비계측 18개 프로세스의 CPU 구간 표본 4,500개를 확인했다. CTest 133개·Python 430개가 통과했다.
- **적용 범위.** 헤드리스 공통 수명과 구조 비교다. 최종 제품 상태·수명 API, 화면 지연과 G2 판정은 후속 검증에서 다룬다.
- [검증 규약](research/LIFECYCLE_STUDY_PROTOCOL.md) · [보고서와 원시 기록](research/LIFECYCLE_STUDY_REPORT.md) · [작성 후보 중첩 검증](research/NESTED_STATE_COMPARISON_REPORT.md).

<a id="p2-07"></a>
### P2-07 상태 모델 비교 완료

- **완료 범위.** explicit update, observable, computed, signal/slot을 같은 모델·15개 이벤트·32/256/1,024행에서 비교했다. 상태와 파생값, 실제 알림 순서, 중복 제거, 재마운트와 구독 해제를 독립 Python 기준과 대조했다.
- **완료 근거.** 12개 계수 실행과 36개 비계측 실행, 표본 2,700개를 검증했다. 작업자 FIFO, 이전 세대와 다른 소유자 작업 거부, drain 중 게시, 큐 포화·종료 후 구독 해제를 재현했다. CTest 132개와 Python 430개를 통과했다.
- **적용 범위.** 등록된 모델의 변경부터 바인딩 전달까지의 단일 장비 CPU 비용이다. 제품 상태 API·일반 컴포넌트의 비동기 효과·실제 화면 지연은 후속에서 검증한다.
- [규약](research/STATE_MODEL_PROTOCOL.md) · [보고서와 원시 기록](research/STATE_MODEL_REPORT.md).

<a id="p2-08"></a>
### P2-08 Flex·크기 제약·캐시 무효화 — 완료

- **완료 범위:** 가로·세로 Flex, 균등 열 Grid, 양축 크기 제약, 실제 글꼴과 폭에 따른 텍스트 높이, 전체 재계산과 증분 캐시.
- **완료 근거:** Flex·양축 제약·DirectWrite·캐시 무효화 검증. 유리수 기준 516건과 전체 배치 204개 일치. 18개 비계측 process의 1,836개 event와 전체 CTest 125개·Python 430개가 통과했다.
- **적용 범위:** Windows DirectWrite와 독립 연구 레이아웃에서 검증했다. 플랫폼 공통 글꼴 어댑터와 제품 통합은 후속 제품 단계에 있다.
- **근거:** [규약](research/FLEX_LAYOUT_PROTOCOL.md) · [Flex 결과](research/FLEX_LAYOUT_REPORT.md).

<a id="p2-09"></a>
### P2-09 렌더링 구조 대안 — 완료

- **완료 범위:** 즉시 명령, display list, 유지형 장면 그래프, dirty tile 재생. painter order·중첩 clip·배치 분할·부분 갱신의 정확성과 CPU 비용을 비교했다.
- **완료 근거:** 독립 전체 픽셀 128 frame, 32개 정확성 process, 비계측 36개 process의 3,024개 event, CTest 126개·Python 430개 통과.
- **실패 복구:** 잘못된 입력을 게시 전에 거부하고 픽셀 처리 중 실패 후 이전 framebuffer를 복원했다. 같은 편집을 재시도해 기준 출력에 도달했다.
- **적용 범위:** CPU headless 픽셀 합성과 순서를 보존하는 배치 준비. GPU 제출과 제품 렌더러 통합은 후속 단계에 있다.
- **근거:** [규약](research/RENDERING_STRUCTURE_PROTOCOL.md) · [보고서와 원시 기록](research/RENDERING_STRUCTURE_REPORT.md).

<a id="p2-10"></a>
### P2-10 플랫폼 입력·접근성 의미 구조 완료

- **완료 범위.** 공통 포인터·키 라우팅, 포커스·캡처, IME 조합의 시작·갱신·확정·종료·취소, role/name/value·계층·안정 식별자·bounds를 구현했다.
- **완료 근거.** 실제 Windows HWND의 포커스·캡처 전환과 `WM_GETOBJECT`를 통한 UI Automation 클라이언트 조회를 확인했다. 독립 실행 3회에서 공통 6개·Windows 7개 항목이 매번 통과했다. CTest 127개와 Python 430개를 통과했다.
- **적용 범위.** IME는 주입한 Unicode 데이터와 실제 Win32 메시지 경로, 유휴 IMM32 조회를 검증했다. 사용자 IME 세션·후보창·TSF·스크린 리더·다른 OS는 Phase 7 및 제품 검증에서 추적한다.
- [규약](research/PLATFORM_INPUT_PROTOCOL.md) · [보고서와 원시 기록](research/PLATFORM_INPUT_REPORT.md).

<a id="p2-11"></a>
### P2-11 GraphicsSDK 렌더러 어댑터 완료

- **완료 범위.** 실제 Builder Settings와 중첩 UI 프레임을 안정 SDK 공개 API의 인덱스 geometry·텍스처·D3D12 배치로 변환했다. DirectWrite 영어·한글 glyph run을 atlas에 올렸다.
- **완료 근거.** D3D12 하드웨어·WARP·하드웨어 validation·WARP 복구 실행을 통해 25프레임의 2,962,721 RGBA 픽셀 전체가 CPU 기준과 일치했다. 크기가 다른 두 프레임을 대기 전에 제출했고 장치 복구 후에도 같은 화면을 재현했다. validation 오류 및 종료 자원·pending 제출 수가 0이었다. CTest 131개와 Python 430개를 통과했다.
- **적용 범위.** Windows D3D12 offscreen과 지정된 WARP 장치 제거에 대한 결과다. 제품 통합·swapchain·실제 표시·다른 GPU backend는 Phase 5에서 추적한다.
- [규약](research/SDK_RENDERER_PROTOCOL.md) · [보고서와 원시 기록](research/SDK_RENDERER_REPORT.md).

<a id="p2-12"></a>
### P2-12 후보 정확성·비용·변경 비교 — 완료(등록 연구 비교)

- **완료 범위:** 세 독립 작성 후보의 기준/C1/동적/local·중첩6경로 정확성/수명, 구간 비용·복사/모델/보존/메모리 대안, 별도 순수 layout·C2 같은 변경/진단의 등록 연구 비교를 완료했다. 최신 CTest124개/Python430개가 통과했다.
- **완료 근거:** 중첩6process/456Frame·각 logical47/47/live0/owner3 해제, layout12process gate·비계측18process/2,520 sample event, C2 새12snapshot/60build/48recording/864Frame·예상 compile9/startup3거부/복구·원본 복귀를 확인했다. 독립 검증으로 source별 감사10개의2,418파일 hash 항목·최신 관련 source bytes·통계/CSV/진단을 대조했다.
- **해석 경계:** 한 AI의 알려진 patch replay는 새 작성 TTM/blind TTD나 실제 사람군이 아니다. 해당 지표는 null이다. 이전 source의 모델/비용 자료는 재사용했고 새 표본과 합치지 않았다. G2/제품 Core/GPU·일반 state/lifecycle/layout/render/platform 전체 완료나 문법 채택은 선언하지 않았다.

| 하위 작업 | 상태 | 완료/미완료 이유 |
|---|---|---|
| 세 후보 기준17단계 | 완료 | 전체 node/paint·값·순서 대조 |
| 세 후보 C1 18단계 | 완료 | callback·반응형·오류 복구·수명과 Settings9 frame 불변 |
| 세 후보 동적 목록14단계 | 완료 | 삽입/삭제/같은 ID 재삽입·clear·과거 event 거부 |
| 세 후보 host local state21단계 | 완료 | 두 scope/key별 count/generation·props·논리 통계·전체 화면6경로 대조 |
| 규모별 비용 비교에 Hybrid 추가 | 완료 | 네 경로8/32/128·36 process/1,404 frame·구간 통계/CSV 검증 |
| 모델 transaction 복사 계수 | 완료 | 네 경로counts/control24 process·168 frame·copy39·부분 변경 rollback·빌드 분리 검증 |
| Hybrid 입력 사전 검사 대안 | 완료 | 전후12 process/84 frame·typed copy1→0·정상/거부·수명·기본 target 분리 검증 |
| 정상 모델 복사 축소 대안 | 완료 | whole/shared12 process/96 frame·행N→1/포인터 목록N·불변 root/rollback·수명 |
| 공유 행 모델 구조 변경 | 완료 | 전후12 process/252 trace frame·fresh/참조 계수·history/identity·해제·rollback·수명 |
| 전체/공유 모델 비용 비교 | 완료 | counter-free36 process/2,340 frame·sample360 cycle·생성/갱신/frame/해제 구간·통계/CSV 보존 |
| 공유 모델 보존 root 비용 | 완료 | 한도0/1/4·108 process/7,020 current frame·check replay540 frame·FIFO/capture/제거/해제·과거 화면/실제 수명 |
| 초기/보존 모델 메모리 계측 규약 | 완료 | requested-byte 범위·72조건/216process 계획·독립 데이터/수지14검사의 규약/합성 검증 단계 |
| native 할당 관측자·수지 검증 probe | 완료(저수준) | 3process/66canary·양성27/기대fault39·실제 이벤트/수지·링크 분리. 모델 연결은 아래 gate로 분리 |
| 모델 메모리 probe 연결·정확성 검증 | 완료 | 72조건144process·현재360/과거540 Frame·reference360·실제 요청/최종0 수지·관측/control 링크 분리 |
| 초기/보존 모델 메모리 pilot | 완료 | 72조건×3회216process·수치/event/profile72조건 일치·최종0 수지·원시/집계 CSV 보존 |
| 일반 중첩 state/lifecycle 공통 규약 | 완료(규약/oracle) | 40checkpoint/76action·reference Frame76·도메인 C++ 입력/14검사. 이후 native 증거는 아래 분리 |
| Builder 중첩 state/lifecycle 구현·검증 | 완료 | 독립 State/path·commit reconcile·실제 callback·40checkpoint/76Frame·logical47/47/live0·owner3 해제·과거 Frame 불변 |
| DSL AST 중첩 state/lifecycle(copy/shared) | 완료 | 두 경로의 독립 Environment/schema·AST98평가/Frame76·rollback·빈 rows/수명과 전체 회귀 검증 |
| DSL AOT 중첩 state/lifecycle(copy/shared) | 완료 | 생성 renderer/action/schema·frontend0/compiled98·같은 상태/Frame·copy/shared·수명 검증 |
| Hybrid 중첩 state/lifecycle | 완료 | 재귀 typed local cell·외부 style3회·snapshot98평가/Frame76·원본 Frame/Owner/Styles 해제 검증 |
| 일반 중첩 state/lifecycle | 완료(등록 과제) | native6경로/456Frame·각 logical47/47/live0·실제 owner3 해제. 범용 자동 state/effect/async는 제품 후속 |
| 순수 layout·전체/증분 대안 | 완료(등록 과제) | 독립 tree/box·12process gate/168witness·비계측18process/2,520 sample event·계수/구간/수명/CSV |
| 통제된 작성/진단/비용 비교 | 완료(등록 C2) | 같은 label/button·missing field·12snapshot/60build/864Frame·예상 거부9+3/복구·20통계 group/CSV. TTM/blind TTD null |

- **본 요청의 현재 상태 — 완료:** 등록 계획7단계를 모두 마쳤으며 남은 P2-12 등록 작업은 없다. 후속 과제를 이 완료 범위와 구분해 관리한다.
- **후속 과제.** P2-06 컴포넌트 수명, P2-07 상태 모델, P2-08 Flex·제약·증분, P2-09 렌더링 구조, P2-10 플랫폼 입력·접근성, P2-11 GraphicsSDK 어댑터 및 P1-09 코드·진단 비교와 P1-08 반복 변경·진단 계측을 완료했다. P1-10은 참여자 대기이며 P1-11은 화면 밖 반복 계측을 마치고 실제 창 표시 검증을 기다린다.
- **근거:** [P2-12 종합 완료](research/P2_12_COMPARISON_REPORT.md), [C2 통제 결과](research/CONTROLLED_CHANGE_REPORT.md), [순수 layout 결과](research/PURE_LAYOUT_REPORT.md), [중첩6경로](research/NESTED_STATE_COMPARISON_REPORT.md), [완료 계획](research/P2_12_COMPLETION_PLAN.md), [메모리3회 pilot](research/MODEL_MEMORY_PILOT_REPORT.md).

## 상태 갱신 규칙

1. 진행중 작업은 **끝난 부분 → 미완료 이유 → 다음 작업 → 완료 판정 → 환경/참여 조건 → 근거**를 함께 갱신한다.
2. 다음 우선 항목과 실제 실행 항목은 정본의 focus/active_task를 분리한다. `▶`는 실제 진행중인 새 작업 하나에만 붙인다.
3. 새 보고서가 생기면 옛 보고서의 당시 상태를 덮어쓰지 않고 현재 현황에서 최신 근거로 연결한다.
4. 새 구현/실험 없이 상태 설명만 보완한 경우 검증 수나 완료 작업 수를 늘리지 않는다.
5. PC 전경이나 실제 참여/장비가 필요한 작업은 조건을 적고, 조건 충족 전 자동 실행하거나 완료 처리하지 않는다.
