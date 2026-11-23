# P1-09 코드 복잡도·진단 품질 비교 결과

2026-11-18에 Qt Quick, Slint, Dear ImGui, RmlUi의 M1 `MetricCard`와 Latency 버튼에서 카드 텍스트까지의 경로를 비교했다. 소스 기준은 `0c86d6d`다. 비교할 수동 파일과 정확한 행 범위를 등록하고 생성 C++·moc·외부 라이브러리·공통 관찰기를 범위에서 제외했다. [규약](COMPLEXITY_DIAGNOSTICS_PROTOCOL.md) · [소스 범위와 주입 fixture](../../fixtures/complexity-diagnostics.json)

## 수동 작성 범위와 변경 표면

카드 정의와 주변 값 전달 경로를 따로 셌다. 표의 각 쌍은 코드가 있는 행 / 어휘 항목이다. 어휘 항목은 주석과 공백을 빼고 구두점을 포함하며 문자열 리터럴을 한 항목으로 센다. 같은 행에 섞인 레이아웃·관찰 코드는 원문대로 포함했다. M1 diff는 카드 추출, 토큰과 배치 등 원래 등록 변경 범위다. 당시 journal과 구현 커밋의 파일별 추가·삭제 행이 일치했다. [대상별 원시 요약](../../benchmarks/results/authoring-prototypes/2026-11-18/complexity-diagnostics-01/summary.json) · [이전 M1 기능 검증](M1_REPORT.md)

| 대상 | 카드 정의 행 / 어휘 | 등록 경로 행 / 어휘 | 수동 파일 | 코드에 나타난 기술 수 | M1 변경 파일 / 추가 / 삭제 |
|---|---:|---:|---:|---:|---:|
| Qt Quick | 13 / 78 | 24 / 434 | 4 | 8 | 4 / 54 / 15 |
| Slint | 8 / 90 | 22 / 558 | 3 | 8 | 3 / 56 / 17 |
| Dear ImGui | 12 / 182 | 13 / 327 | 2 | 8 | 3 / 46 / 10 |
| RmlUi | 14 / 164 | 19 / 422 | 2 | 8 | 3 / 49 / 10 |

- Qt Quick은 QML 속성·Repeater와 C++ `Q_PROPERTY` 알림 및 컨텍스트 연결을 요구한다. Slint는 선언형 반복과 레이아웃 함수 위에 생성된 C++ API, `VectorModel` 행 갱신을 연결한다.
- Dear ImGui는 draw list와 명시적 배치·ID 스택을 사용하고 draw 때 현재 C++ 상태를 읽는다. RmlUi는 마크업 인스턴스·DOM ID·이벤트 리스너를 연결하고 요소의 내용을 명시적으로 갱신한다.
- 카드 정의 행 수와 어휘 수는 압축된 문법과 도우미 코드에 서로 다른 영향을 받는다. 등록 기술은 대상마다 8개였고, 필요한 기술의 성격과 배치가 달랐다. 이 표는 전체 Dashboard 코드량, 학습 시간 또는 제품 복잡도 점수와 별개의 관찰이다.

## 동일 위치의 두 진단과 복구

실제 카드의 텍스트 소비 위치에서 미정의 입력과 문자열 대신 `bool`을 각각 주입했다. 정상 대조 4개, 예상 오류 8개, 바이트 단위 복구 뒤 재검증 8개가 통과했다. 모든 오류가 실제 수정 파일·행을 보고했다. 정확한 토큰을 가리킨 경우는 6개였고, 두 C++ 타입 오류는 텍스트 함수 호출을 가리켰다.

| 대상과 도구 | 미정의 입력 파일:행:열 | 잘못된 타입 파일:행:열 | 진단에서 확인한 수정 단서 |
|---|---|---|---|
| Qt Quick 6.8.3 `qmllint` | `MetricCard.qml:14:108` | `MetricCard.qml:14:103` | 누락 속성명, `bool` → `QString`. 엄격한 경고 정책 `-W 0`에서 거부 |
| Slint 1.13.1 컴파일러 | `metric-card.slint:8:77` | `metric-card.slint:8:72` | 누락 속성명, `bool` → `string`. 실제 `app.slint` 컴파일에서 거부 |
| Dear ImGui / MSVC | `metric_card.hpp:11:120` | `metric_card.hpp:11:37` | `C2065`에서 미정의 식별자, `C2665`의 오버로드 상세에 `bool`·`const char *` |
| RmlUi / MSVC | `metric_card.hpp:10:63` | `metric_card.hpp:10:51` | `C2065`에서 미정의 식별자, `C2664` 본문에 `bool`·`const Rml::String &` |

미정의 입력 진단은 잘못된 이름을 보여 줬고, 타입 진단은 문자열이 필요한 지점을 보여 줬다. 여덟 사례 모두 원래 `label`을 제안하는 자동 수정 정보는 없었다. 복구는 등록한 원래 표현식을 돌려놓고 같은 도구를 다시 실행해 확인했다. stdout·stderr의 인코딩과 SHA-256을 함께 기록했다. [원시 진단 목록](../../benchmarks/results/authoring-prototypes/2026-11-18/complexity-diagnostics-01/summary.json)

## 동작 오류와 완료 범위

이전 D1의 네 원시 기록도 재검증했다. 각 결함은 정상 빌드를 통과한 뒤 C++ 값 42와 카드 관찰값 24가 갈라졌다. Slint는 공개 repeater 모델 값과 화면 캡처를 사용했다. 공통 `M.render-update` 검사만 실패했고 바이트 복구 뒤 카드 값 42와 19/19 검사를 다시 확인했다. 해당 검출 메시지는 공통 관찰기에서 나왔다. 이번 네 도구의 정적 진단과 당시 실행 증거는 각각의 결과로 보존했다. P1-08에서 반복 변경과 원인을 가린 자동 진단을 검증했다. 사람군 TTD와 독립 실행자 비교는 P1-10에서 추적한다. [D1 원본 결과](DEBUG_BINDING_REPORT.md) · [P1-08 반복 결과](REPEATED_CHANGE_REPORT.md)

## 재현과 검증

Windows의 고정 Qt·Slint·Dear ImGui·RmlUi 및 Visual Studio 2022를 사용한다. 도구는 Git의 기준 소스를 새 작업 디렉터리에 추출한다. 전체 Release CTest 134개와 Python 439개가 통과했고, 진단 도구 검증 9개를 이 수에 포함했다. [전체 회귀 원문](../../benchmarks/results/authoring-prototypes/2026-11-18/complexity-diagnostics-contracts-01.json) · [SHA-256 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/complexity-diagnostics-audit-01.json)

```powershell
python tools/compare_complexity_diagnostics.py --work out/p109-review --output out/p109-review-results
python tests/test_complexity_diagnostics.py
```
