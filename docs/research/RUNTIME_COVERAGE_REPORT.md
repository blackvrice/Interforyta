# P1-14 반복 실행과 통계의 통합 재검증

[격리 데스크톱 반복 집계](#격리-데스크톱-반복-집계)에 두 보관본을 추가한 결과와 최신 재실행 명령을 기록했다.

R1 시작 관찰, R2 목록, R3 유휴, R4 구성 요소·단계·계측 설정, ANIM의 기존 실행을 한 도구로 재생했다. 각 과제의 검증기로 원자료와 기존 집계를 대조했다. 보관본과 환경 파일의 SHA-256을 등록하고, 새로 생성한 통합 산출물도 바이트 단위로 검증한다. [고정 카탈로그](../../fixtures/runtime-coverage.json) · [통합 도구](../../tools/runtime_coverage.py)

## 검증한 반복 범위

| 연구 | 통과/계획 프로세스 | 통계에 쓴 관찰 | 준비 관찰 | 반복 상태 |
|---|---:|---:|---:|---|
| R1 시작 관찰 | 40/40 | 40 시작 | 0 | 완료 |
| R2 목록 | 24/24 | 36,000 요청 | 3,600 | 완료 |
| R3 유휴 본 실행 | 1/12 | 0 창 | 0 | 불완전 |
| R3 유휴 파일럿 | 4/4 | 12 창 | 0 | 완료 |
| R4 구성 요소 반복 | 36/36 | 288 요청 | 144 | 완료 |
| R4 단계 구간 | 36/36 | 288 요청 | 144 | 완료 |
| ANIM 화면 밖 | 24/24 | 14,400 프레임 | 2,880 | 완료 |
| R4 계측 설정 | 120/120 | 3,840 요청 | 1,440 | 완료 |
| 실제 창 GDI | — | — | — | 환경 대기 |
| 외부 입력→표시 | — | — | — | 환경 대기 |

R3 본 실행은 계획한 36개 창 중 6개가 결과를 남겼다. 전체 프로세스와 상태 기준을 통과한 창은 5개지만 대상·상태별 세 회차를 모두 갖춘 조건은 0개다. 본 통합 통계에 사용하는 본 실행 창은 0개다. 파일럿은 별도 4프로세스·12창이다. 창 상태 유지 실패와 창을 관찰하지 못한 프로세스는 각각 사유가 있다. [R3 본 실행과 파일럿](RUNTIME_IDLE_REPORT.md) · [대상·상태별 R3 범위](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-01/idle-coverage.csv)

## 집계와 추적

- **프로세스별 통계.** 준비 표본을 제외하고 nearest-rank P50/P95/P99와 최소·최대·평균·표본분산·표준편차를 계산한다. ANIM은 같은 방식으로 기존 원자료에서 재검증한 분포를 가져온다. RGB 간격은 연속 측정 프레임 사이의 간격이어서 프레임 수보다 표본 하나가 적다.
- **독립 프로세스 집계.** 보관본·공식/파일럿 구분·대상·크기·계측 설정·연산·지표·단위가 같은 행의 프로세스별 P50을 집계한다. 독립 프로세스 수와 그 프로세스들에 들어간 표본 수를 각각 표시한다. n=1의 표본분산과 표준편차는 결측이며, n=3의 nearest-rank P95/P99는 최대값이다.
- **환경과 범위.** 실행 파일·소스 목록 지문, 원자료 경로와 해시, 기록된 OS·빌드 설정·렌더러를 남긴다. 기록된 HEAD, Git 작업 트리의 변경 여부, 실제 소스 목록 지문을 각각 보존한다. 기존 기록에 값이 없는 VSYNC나 backend는 결측으로 남는다. ANIM의 약 60Hz는 호스트 예정 시각이다.
- **실패와 미지원.** 조회를 끈 설정과 소프트웨어 경로의 미지원 GPU, 독립 레이아웃 준비 경계의 부재를 이유와 함께 보존한다. 실제 창의 GDI 완료와 외부 입력→표시에는 본 실행 표본이 없다. 운영 중인 PC에서 표시·전경 조건이 확보되면 별도 수집을 진행한다.

8개 보관본의 **919개 파일**과 **296개 프로세스 기록**을 검증했다. 통합 산출물에는 프로세스별 통계 **13,772행**과 반복 통계 **4,620행**이 있다. 환경 대기 2건과 R3 창 48개의 상태도 함께 보존했다. 전체 Release CTest **140개**, Python **494개**가 통과했다. [범위 요약과 해시](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-01/summary.json) · [전체 회귀 감사](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-audit-01.json)

## 재실행

```powershell
python tools/runtime_coverage.py --catalog fixtures/runtime-coverage.json --output out/p114-coverage
python tools/runtime_coverage.py --catalog fixtures/runtime-coverage.json --output out/p114-coverage --audit
```

기존 보관본에서 재계산하는 명령이다. 결과는 새 폴더에 쓰며, 감사 시 기존 보관본과 생성된 전체 파일을 다시 확인한다. 이전 Windows 절대 경로는 기록에 남아 있고 실제 읽기는 저장소 기준 상대 경로로 한다. Git에서 보관하지 않은 로컬 PPM은 목록에서 제외한다. [프로세스 장부](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-01/processes.csv) · [프로세스별 통계](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-01/process-statistics.csv) · [반복 통계](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-01/repeat-statistics.csv)

## 격리 데스크톱 반복 집계

기본 카탈로그에 P1-11과 P1-13의 격리 데스크톱 보관본을 등록했다. 기존 카탈로그의 SHA-256과 두 새 보관본의 전체 파일 목록을 확인한다. 수집 때의 실행 파일 지문과 감사에 기록한 소스 지문을 사용하며 당시 기록에 없는 실행 환경 지표는 결측으로 유지한다. [기본 카탈로그](../../fixtures/runtime-coverage-with-preview.json) · [GDI 원자료](../../benchmarks/results/runtime-preview/2026-11-23/isolated-gdi-01/summary.json) · [입력→GDI 원자료](../../benchmarks/results/runtime-preview/2026-11-23/isolated-input-gdi-01/summary.json)

| 격리 보관본 | 독립 프로세스 | GDI 단계 | 입력 전환 | 통계 조건 |
|---|---:|---:|---:|---:|
| GDI v1 | 12 | 48 | — | 32 |
| 입력→GDI v2 | 12 | 48 | 36 | 56 |

각 보관본은 파일럿으로 기록한다. 원시 나노초 표식에서 요청→GDI와 RGB→GDI를 다시 계산한다. v2는 이전 단계의 키 수락과 다음 단계의 요청·GDI를 연결한다. 프로세스 장부의 관찰 수는 페인트 단계다. 별도 입력 지표의 표본 수는 지표별 반복 통계에 있다. 같은 대상·연산·지표의 새 프로세스 세 개를 묶으며 두 보관본 사이의 표본은 합치지 않는다. [격리 프로세스 기록](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-preview-01/preview-processes.csv) · [격리 반복 통계](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-preview-01/preview-repeat-statistics.csv)

최신 집계는 **10개 보관본, 973개 파일, 프로세스 기록 320개, 프로세스별 통계 14,036행, 반복 통계 4,708행**이다. R3 본 실행 창은 5/36개가 검증됐고 세 회차를 갖춘 조건은 0개다. 실제 표시 환경의 창 GDI와 외부 입력→표시에는 집계 가능한 표본이 없다. 기존 카탈로그의 결과와 새 카탈로그의 결과를 각각 재감사했고, 런타임 도구 CTest 8개와 Python 검사 114개가 통과했다. [통합 요약](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-preview-01/summary.json) · [감사](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-preview-01/audit.json)

아래 명령은 전체 CSV를 생성한다. 저장소에는 통합 요약·해시와 이번에 추가한 격리 통계 행을 보관했다. [격리 프로세스별 통계](../../benchmarks/results/runtime-coverage/2026-11-23/coverage-preview-01/preview-process-statistics.csv)

```powershell
python tools/runtime_coverage.py --output out/p114-coverage-with-preview-new
python tools/runtime_coverage.py --output out/p114-coverage-with-preview-new --audit
```
