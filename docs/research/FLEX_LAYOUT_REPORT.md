# P2-08 Flex·제약·글꼴·캐시 무효화 연구 결과

**2026-11-18 · Asia/Seoul**에 P2-08의 레이아웃 연구를 완료했다. 가로·세로 Flex의 grow/shrink,
min/max 재배분, 줄바꿈·간격·정렬, 균등 열 Grid와 가변 행 높이, 폭·높이의 고정/백분율/auto
제약을 구현했다. 세로 Flex의 auto basis는 주어진 폭에서 줄바꿈한 텍스트와 중첩 자식의 높이를
반영한다. overflow는 좌표와 함께 반환한다. 세부 동작은 [실험 규약](FLEX_LAYOUT_PROTOCOL.md)에 기록했다.

Windows x64 Release에서 고정 좌표 예제 9개와 유리수 기준의 배분 516개가 일치했다.
크기 16/64/256의 전체 재계산과 증분 캐시를 계수 및 비계측 대상으로 각각 실행해 12개 process의
전체 배치 204개를 대조했다. 텍스트 수정, 숨김·재표시, 순서 변경, resize, Grid 구성,
글꼴 교체, 삭제·재삽입, 같은 ID의 다른 원본, 잘못된 제약·없는 글꼴 거부와 재시도를 검증했다.
각 cycle 끝에 원본의 약한 참조가 만료됐고 캐시를 비운 뒤에도 이전 좌표 배열을 재생성할 수 있었다.

DirectWrite는 설치된 Segoe UI, Malgun Gothic, Consolas에서 텍스트 폭·줄 높이·baseline을 읽는다.
16 DIP Segoe UI의 `iiiiiiii`와 `WWWWWWWW`는 각각 **31 DIP**, **120 DIP**였고,
같은 W 문자열은 Consolas에서 **71 DIP**였다. 18 DIP Malgun Gothic의 `한글 레이아웃`은
폭 **115 DIP**, 높이 **24 DIP**였다. 65 DIP 줄바꿈에서 동일 영어 문장의 높이는
**22→86 DIP**, 줄 수는 **1→4**로 바뀌었다.
텍스트와 상자의 절대 baseline, 제한 높이 초과, 글꼴 세대 변경 후 재측정을 검증했다.
[DirectWrite 텍스트 지표](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/ns-dwrite-dwrite_text_metrics) · [줄별 지표](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-getlinemetrics)

## 전체 재계산과 증분 캐시

원본은 immutable tree다. 한 편집은 해당 node와 조상만 교체한다. 캐시는 원본 소유권과 양축 offer를
사용해 하위 트리의 상대 좌표를 보존한다. 만료 원본을 제거하고 원본별 최근 offer 두 개를 보존한다.
전체 방식은 solve가 끝날 때 해당 solve의 임시 계산을 비운다. 글꼴 공급자를 교체하면 모든 측정을
폐기한다. 각 방식의 절대 좌표 기록은 동일한 가시 트리를 순회한다.

비계측 바이너리로 **18개 process**를 순차 실행했다. 각 process에서 warmup 2회를 제외한
6회 × 17개 event를 집계해 **1,836개 측정 event**를 보존했다. 아래는 256개 card의
구간별 process 중앙값 3개에 대한 중앙값이다. 시간 단위는 µs이고 괄호는 세 중앙값의 범위다.
횟수는 별도 계수 바이너리의 한 정확성 cycle에서 관찰했다.

| 동작 | 방식 | 계산 / 캐시 적중 / 글꼴 호출 | 편집·검증 | solve·정리 | 좌표 기록 |
|---|---|---:|---:|---:|---:|
| initial | full | 769 / 0 / 512 | 122.7 | 18428.0 (18000.2~18834.8) | 67.0 |
| initial | cached | 769 / 0 / 512 | 119.5 | 18243.8 (18070.8~19042.0) | 50.5 |
| idle_again | full | 769 / 0 / 512 | 141.1 | 19327.8 (19139.6~19662.8) | 62.6 |
| idle_again | cached | 0 / 1 / 0 | 119.6 | 5.5 (5.2~5.5) | 18.6 |
| text | full | 769 / 0 / 512 | 139.5 | 19323.5 (18066.5~20642.3) | 53.8 |
| text | cached | 4 / 255 / 2 | 119.8 | 196.2 (194.8~211.4) | 21.0 |
| resize | full | 769 / 0 / 512 | 139.5 | 19234.1 (17897.2~20392.6) | 57.0 |
| resize | cached | 769 / 0 / 256 | 120.6 | 5174.4 (5168.0~5465.1) | 63.6 |
| font_generation | full | 769 / 0 / 512 | 132.7 | 19777.7 (18083.7~20100.2) | 71.4 |
| font_generation | cached | 769 / 0 / 512 | 274.0 | 18542.9 (18373.2~19163.9) | 55.5 |

텍스트 하나를 편집했을 때 배치 계산은 769회에서 4회로 줄었다. 폭을 바꾸면 769개 배치를 다시
계산했지만 무제약 글꼴 측정을 재사용해 글꼴 호출은 절반으로 줄었다. 초기 배치와 글꼴 공급자
교체에는 캐시를 채우는 비용이 들었다. 좌표 기록과 입력 검증의 비용은 가시 트리나 입력 크기에 따라 달라진다.
호스트의 OS 캐시·전력·동시 실행 부하는 별도로 제어하지 않은 Windows 연구 측정이다.

전체 CTest **125개**와 Python **430개**가 통과했다. 실제 실행 소스는
`2fb7a16`, 컴파일러는 MSVC 19.44.35228.0이다.
DirectWrite를 사용한 실제 글꼴 검증 범위는 Windows이며 다른 OS 글꼴 어댑터와 제품 레이아웃 API는 후속 단계에 있다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/flex-layout-contracts-01.json) · [원시 실행 및 통계](../../benchmarks/results/authoring-prototypes/2026-11-18/flex-layout-01/summary.json) · [감사](../../benchmarks/results/authoring-prototypes/2026-11-18/flex-layout-audit-01.json)

같은 작업은 Visual Studio x64와 Python이 있는 환경에서 재현할 수 있다.

```powershell
cmake -S . -B out/flex-review -G "Visual Studio 17 2022" -A x64 -DGUI_BUILD_FLEX_LAYOUT_STUDY=ON
cmake --build out/flex-review --config Release --target gui_flex_layout_counts gui_flex_layout_timing
ctest --test-dir out/flex-review -C Release -R flex_layout_native_contracts --output-on-failure
python tools/verify_flex_layout.py --counts out/flex-review/Release/gui_flex_layout_counts.exe --timing out/flex-review/Release/gui_flex_layout_timing.exe --output out/new-flex-evidence
```
