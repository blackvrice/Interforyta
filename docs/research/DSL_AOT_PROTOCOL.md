# P2-04 DSL AST/AOT 경로와 비용 pilot 규약

등록일: **2026-11-11 · Asia/Seoul**. [기계 판독 규약](../../fixtures/dsl-execution.json).
동일 DSL·domain·관찰 계약에서 AST 해석과 DSL→C++ 생성을 비교한다. AOT는 별도 작성 후보가 아니라
후보 B의 실행 대안이다. Builder와의 생산성/성능 순위나 최종 구조를 판정하지 않는다.

## 구현·정확성 조건

빌드 시 native `gui_dsl_codegen`이 원본 `.gui`를 파싱·타입 검사하고 조건/반복/표현식을 C++ 함수로
생성한다. 실행 시에는 그 native 함수를 사용한다. AST를 데이터로 저장해 다시 해석하는 경로는 아니다.
생성된 함수도 공통 DSL Session의 모델·action·수명 규칙과 generic Value/map lookup을 사용한다.

AST/AOT 모두 Settings 9단계와 Dashboard 부분 8단계의 원시 node/paint를 같은 Python 계약과 대조한다.
host가 실행 경로 카운터를 별도 stderr JSON에 기록한다. AST는 frontend 2회/해석 frame 17개,
AOT는 frontend 0회/native frame 17개여야 한다. 두 경로를 같은 candidate ID로 기록하되 실행 변형을
관찰 카운터로 구분한다. 이는 first-party 계측이며 독립적인 외부 실행 인증은 아니다.
runtime 오류 위치/코드·layout·중복 ID·산술 overflow·lazy select·Unicode와 이벤트 수명도 차등 검사한다.
문법/타입 오류에서 생성기는 실패하며 이전 output을 덮어쓰지 않는다.

## 실행 비용 pilot

Windows/Release에서 mode별 새 process 3회, 회차마다 mode 순서를 뒤집는다. process마다 준비 10 cycle과
측정 30 cycle을 실행한다. 각 cycle은 두 Session 생성 후 전체 17단계 과제를 수행하고 해제한다.
총 process 6개, cycle 240개(준비 60/측정 180)다. 반복 통계는 세 process 중앙값의 min/median/max다.
각 process 통계에서 준비를 제외한다. 300개 미만 표본의 예비 측정이며 tail latency/일반 성능 순위가 아니다.

| 지표 | 측정 경계·의미 |
|---|---|
| `prepare_wall_ms` | 두 Session 생성 직전→생성 완료. domain·schema/action 준비 포함, AST 경로는 DSL frontend 포함 |
| `fixture_wall_ms` | 생성된 Session 전달→17단계 실행·domain assertion·논리 기록 생성과 Session 해제 완료 |
| `private_bytes` | trace JSON 직렬화·호환성 hash 이후 Win32 process private memory snapshot |
| `working_set_bytes` | 같은 시점의 process working set |
| `peak_working_set_bytes` | 같은 process의 lifetime peak working set. 한 cycle의 delta/peak가 아님 |

시간은 `steady_clock` 경과 시간이다. 순수 UI CPU/layout 시간·GPU 시간·OS input/display latency로
부르지 않는다. trace JSON 직렬화·호환성 hash·메모리 조회는 시간 구간 밖에 있다.
memory에는 host/runtime/allocator/계측 코드도 포함하며 전체 heap allocation 수가 아니다.
지원되지 않는 플랫폼 메모리 값은 사유와 `null`을 유지한다.

모든 cycle에서 전체 trace wire의 FNV-1a64를 Python oracle로 만든 wire와 대조한다.
이는 반복의 내용 호환 검사이며 암호학적 증명이 아니다. source/binary/receipt/profile/CSV에는 SHA-256을 쓴다.
native profile의 cycle 순서·warmup bool·frontend/frame 카운터·유한 시간·메모리 상태도 검사한다.

```powershell
python tools/compare_dsl_execution.py --build out/authoring-contract --output out/my-dsl-cost-pilot
```

PC 전경을 요구하지 않으며, 사용 중인 PC의 다른 process·스케줄링·cache를 통제하지 못한다.
profile 수집과 전체 회귀 실행은 순서대로 진행한다. 실패 process와 이전 run은 보존한다.

## 빌드·배포 비용의 별도 관찰

같은 소스에서 AST/AOT를 별도 새 build 디렉터리에 Release/BUILD_TESTING=OFF로 구성한다.
각 배포용 실행 파일 target만 parallel 2로 빌드하고 configure/build receipt를 나누어 기록한다.
AOT 빌드는 native frontend 도구 bootstrap과 C++ 생성·컴파일을 포함한다. AST는 embed·C++ host 빌드다.
각 1회 관찰이며 통제된 반복 build benchmark는 아니다. 새 디렉터리를 cold OS/cache로 부르지 않는다.
배포 실행 파일 bytes, generated header bytes와 frontend 도구 bytes는 별도 기록한다.

AOT 배포 exe의 정상 17단계 실행과 frontend 0회도 검증한다. 빌드 기록의 process wall을 runtime 준비
시간이나 사용자 생산성으로 바꾸지 않는다. incremental build, 반복 clean build, compiler 진단/소스 매핑과
메모리/할당 세부 분석은 후속이다. 양쪽의 전체 원시 결과를 보존하며 개선되지 않는 지표도 보고한다.
