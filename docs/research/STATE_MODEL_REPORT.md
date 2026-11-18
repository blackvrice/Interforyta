# P2-07 상태 모델 비교 결과

2026-11-18에 explicit update, observable property, computed property, signal/slot을 동일한 상태·검증 규칙과 두 UI 바인딩으로 비교했다. 32·256·1,024행에 각각 15개 이벤트를 적용했다. 독립 Python 기준에서 전체 상태와 순서가 포함된 알림 지문을 확인했고 32행 조건은 알림 원문도 대조했다. 12개 계수 프로세스와 36개 비계측 프로세스가 통과했다. [등록 규약](STATE_MODEL_PROTOCOL.md) · [실행 요약](../../benchmarks/results/authoring-prototypes/2026-11-18/state-model-01/summary.json)

## 의존성과 바인딩 처리량

1,024행에서 각 행에 두 바인딩을 연결했다. 아래 무효화는 각 모델의 변경 전달 건수이고 평가는 파생값 계산 건수다. `gate` 이벤트는 선택 분기와 여러 필드를 한 트랜잭션에서 변경한다.

| 모델 | 연결 수 (입력 / 출력) | 비활성 분기 평가 | 로컬 1행 평가 | 활성 분기 평가 | `gate` 무효화 / 평가 |
|---|---:|---:|---:|---:|---:|
| explicit update | 1,024 / 0 | 2,048 | 2,048 | 2,048 | 1,024 / 2,048 |
| observable property | 8,192 / 0 | 2,048 | 2 | 2,048 | 6,146 / 2,048 |
| computed property | 3,072 / 2,048 | 0 | 1 | 1,024 | 2,049 / 1,024 |
| signal/slot | 0 / 2,048 | 0 | 1 | 1,024 | 1,024 / 1,024 |

- observable은 필드별로 무효화를 모아 여러 의존 필드가 한꺼번에 바뀌어도 슬롯을 한 번씩만 계산했다. 행당 두 바인딩이 A와 B를 각각 구독하므로 비활성 분기도 평가했다.
- computed는 분기 변경 뒤 이전 글로벌 필드와 연결을 끊고 새 필드를 추적했다. 한 계산을 두 바인딩이 공유했다. signal/slot은 변경 필드에서 수신 행을 직접 선택하고 한 값을 두 슬롯에 보냈다.
- 네 모델의 실제 알림은 동일했다. 로컬 1행 변경은 2건, 비활성 분기 변경은 0건이었다. 여러 필드를 바꿔 같은 파생값을 보존한 행에서는 바인딩 호출이 있어도 알림이 발생하지 않았다. 검증 실패는 이전 상태와 표시값을 보존했고, 모든 행을 해제한 뒤 연결 수는 0이었다.

## 작업자 전달과 구독 해제

모든 계수 실행에서 실제 작업자가 큐에 등록했고 소유 스레드가 FIFO로 처리했다. 모델에 직접 쓰려는 작업자, 이전 세대 작업, 다른 소유자의 토큰, 범위를 벗어난 변경을 거부했다. 유효한 새 세대 작업과 drain 도중 게시해 다음 drain으로 넘어간 작업을 확인했다. 64개 포화에서 다음 게시를 거부하고 drain 후 새 게시를 받았다. 종료는 남은 작업을 폐기하고 구독을 해제했으며 약한 핸들은 종료 이후 게시를 거부했다.

## CPU 시간 비교

계수를 컴파일하지 않은 Release 실행에서 워밍업 2회 뒤 5회씩 실행했다. 조건마다 3개 독립 프로세스를 순환 배치해 **2,700개 시간 표본**을 모았다. 표는 1,024행에서 프로세스별 중앙값 3개의 중앙값을 µs로 나타낸다. 180개 전체 집계에 세 중앙값과 범위를 보존했다. [전체 이벤트 집계 CSV](../../benchmarks/results/authoring-prototypes/2026-11-18/state-model-01/event_stats.csv)

| 이벤트 | explicit update | observable property | computed property | signal/slot |
|---|---:|---:|---:|---:|
| 전체 mount | 88.8 | 332.2 | 129.3 | 102.0 |
| 비활성 분기 변경 | 51.3 | 20.2 | ≤0.1 | ≤0.1 |
| 1행 로컬 변경 | 46.3 | 0.1 | 0.1 | 0.1 |
| 활성 분기 변경 | 52.0 | 26.8 | 19.1 | 12.1 |
| 분기·여러 필드 배치 변경 | 53.4 | 43.7 | 87.9 | 12.2 |
| 전체 구독 해제 | 55.4 | 214.9 | 72.3 | 53.5 |

이 구현에서 computed는 비활성 분기와 로컬 변경의 평가를 줄였고 전체 분기를 바꿀 때는 의존성 재연결 비용이 발생했다. signal/slot은 이 모델의 변경 규칙을 직접 코딩해 같은 분기 이벤트에서 더 낮은 시간을 보였다. 로컬 변경에서 0.1µs로 표시된 값들은 관찰된 시계 단계에 가까워 계수로 처리량 차이를 확인할 수 있다. 절대 시간은 단일 Windows/MSVC Release에서 커밋부터 바인딩 전달까지의 결과다. 작업자 큐의 왕복 지연, UI 표시, 메모리, 제품 효과 수명과 상태 API 채택은 별도 과제다.

## 재현과 근거

Release 전체 CTest 132개와 Python 430개가 통과했다. 두 타깃의 Release 정의, 바이너리 지문, 원시 실행과 집계는 SHA-256 감사 인덱스에 있다. [전체 회귀 원문](../../benchmarks/results/authoring-prototypes/2026-11-18/state-model-contracts-01.json) · [감사 인덱스](../../benchmarks/results/authoring-prototypes/2026-11-18/state-model-audit-01.json)

```powershell
cmake -S . -B out/state-model-review -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGUI_BUILD_STATE_MODEL_STUDY=ON
cmake --build out/state-model-review --config Release --target gui_state_model_counts gui_state_model_timing
ctest --test-dir out/state-model-review -C Release -R '^state_model_native_contracts$' --output-on-failure
```
