# P1-11 화면 밖 시작·요청 구간 계측 규약

R4의 구성 요소 100·1,000·10,000개 과제와 관찰·픽셀 검사를 사용한다. 네이티브 실행 파일의 별도 `--offscreen-phases` 모드가 요청당 같은 단조 시계의 표식들을 기록한다. 시작 기준은 `main`의 첫 문장이다. 모든 원시 시각을 기준점 이후 정수 나노초로 저장하고, 구간은 두 표식의 차이로 계산한다. [고정 입력](../../fixtures/runtime-components-phases.json) · [R4 공통 과제](RUNTIME_COMPONENTS_PROTOCOL.md)

## 시작과 요청 경계

| 시작 경계 | 끝 경계 | 포함 예 |
|---|---|---|
| `main` 진입 | 어댑터 생성 직전 | Qt 애플리케이션 또는 Slint 플랫폼 초기화, 인자 검사, 출력 경로 준비 |
| 어댑터 생성 직전 | 어댑터 생성 반환 | 어댑터의 초기 구성 요소·모델·렌더러 및 경로별 초기화 |
| 어댑터 생성 반환 | 첫 create 요청 직전 | domain·입력 목록·관찰자 준비 |
| `main` 진입 | 첫 RGB 버퍼 반환 및 이어지는 검증 완료 | 첫 create 요청, 렌더 준비, 읽기·복사와 검증 |

요청에는 기존 순서 `create`, `narrow_layout`, `state_update`, `destroy`를 사용한다. domain과 입력 준비, 프레임 파일 저장, stdout 직렬화는 요청 구간 밖이다.

| 지표 | 시작 → 끝 |
|---|---|
| `request_dispatch_ms` | 어댑터 호출 직전 → 반환 |
| `layout_hook_ms` | 호출 반환 → 명시적 관찰 준비 호출 완료. 지원하지 않으면 `null` |
| `adapter_query_ms` | 관찰 준비 완료 또는 호출 반환 → 항목·배치·라벨 조회 완료 |
| `oracle_verify_ms` | 조회 완료 → R4 정확성 검사 완료 |
| `observation_to_render_ms` | 정확성 검사 완료 → 렌더 함수 직전 |
| `render_prepare_ms` | 렌더 함수 직전 → 어댑터의 그리기 준비 완료 |
| `draw_call_ms` | 그리기 준비 완료 → 그리기 호출 반환 |
| `draw_return_to_rgb_ms` | 그리기 호출 반환 → RGB 버퍼 반환 |
| `rgb_proof_ms` | RGB 버퍼 반환 → 픽셀 검사 완료 |
| `request_to_rgb_ms` | 요청 직전 → RGB 버퍼 반환. 앞선 구간을 포함 |

## 경로별 지원

| 대상 | 관찰 준비와 조회 경계 | 렌더 준비 → 그리기 → RGB 반환 |
|---|---|---|
| Qt Quick | deferred delete 처리와 QML `forceLayout`을 묶어서 계측한 뒤 live item을 조회 | paint device 설정·polish·sync → 소프트웨어 render → 포맷 변환·복사 |
| Slint | live tree 순회 중 lazy 속성·좌표를 읽는다. 개별 준비 경계는 `null` | resize 전달·RGB8 버퍼 준비 → 소프트웨어 render → 복사 |
| Dear ImGui | 버튼 제출·draw list 구성과 관찰이 한 단계다. 개별 준비 경계는 `null` | 숨긴 GL framebuffer 준비 → OpenGL2 backend 제출 → GPU 작업 대기를 포함할 수 있는 읽기와 복사 |
| RmlUi | 스타일과 배치가 포함된 `Context::Update`를 계측한 뒤 DOM을 조회 | 숨긴 GL framebuffer·viewport·BeginFrame → context render·EndFrame → GPU 작업 대기를 포함할 수 있는 읽기와 복사 |

호출 경계는 정확한 엔진 내부 생성·배치·상태 비용으로 해석하지 않는다. GPU 쿼리와 프로세스 자원 조회를 이 실행에서 끈다. OpenGL 백엔드의 기존 draw·texture 계수 오버헤드는 호출 시간에 포함된다. 기존 R4 GPU 및 자원 모드는 해당 지표의 별도 실행 경로다. `visible_gdi_ms`와 실제 표시 장치의 `display_scanout_ms`는 `null`로 유지한다. P1-11에서 실제 창 표시 경계를 확인하려면 별도 표시 실행이 필요하다.

## 검증과 반복

Windows Release에서 네 대상을 프로세스마다 새로 실행한다. 100개 파일럿 네 프로세스가 통과하면 세 회차를 실행한다. 각 회차는 대상 순서를 회전하고 두 번째 회차의 크기 순서를 역순으로 둔다. 각 프로세스에는 준비 1 cycle과 측정 2 cycle이 있다. 실행 전에 기록한 소스·실행 파일 SHA-256이 실행 중 바뀌면 해당 실험을 중단한다.

생성·크기 변경·상태 변경·해제의 실제 관찰과 RGB를 검증한다. 모든 시각의 순서, 지원하지 않는 경계의 결측, 기존 R4 누적 시간과의 일치, 첫 시작 표식과 첫 create 연결을 검사한다. 첫 준비 cycle의 네 전체 프레임은 기존 R4 픽셀 검사에서 추가 확인한다. 시작 시간은 fresh process당 하나다. 요청 시간은 준비를 제외한 프로세스별 두 값의 중앙값을 구한 뒤 그 중앙값들의 최소·중앙·최대와 개수를 제공한다. OS와 드라이버의 캐시를 비우지 않으며 이 결과를 프레임워크 순위에 사용하지 않는다.

`--audit`는 보관된 산출물 해시, 프로세스 원문, 관찰과 시간 표식, CSV, 집계를 재검증한다. 캡처한 원본 PPM은 실행할 때 검사하고 해시를 남긴다. 대표 PNG는 보관본에서 다시 확인한다. [실행·감사 도구](../../tools/runtime_component_phases.py)
