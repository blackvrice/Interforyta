# Phase 1 Editor 공통 기준선 검증

검증일: **2026-10-28 · Asia/Seoul**. **P1-04의 고정 3-pane 공통 실험 범위와 P1-05 Editor 시각 검토 완료**.
가변 splitter/docking, 실제 GPU viewport와 제품용 Editor를 완료했다는 뜻은 아니다.
Phase 1의 변경·생산성·런타임 실험과 G1 전체는 계속 진행 중이다.

## 구현과 검증 결과

RmlUi에 Editor를 추가하고, Qt Quick/Slint/Dear ImGui의 부분 구현을 실제 C++ 상태에 연결했다.
`editor.json`에서 window 1440×900, pane 240/900/300, Scene→Camera/Light/Cube,
Cube 좌표 (0,1,0), console 두 메시지, Ctrl+S와 Cube→Scene 과제를 읽는다.
`tools/editor_assets.py`가 공통 C++ fixture를 생성한다. 생성물은 제품 API가 아니다.

네 대상은 각각 **19/19**, 합계 **76개 Editor 검사**를 통과했다.
기존 Settings 76개와 Dashboard 76개도 같은 최종 소스로 통과하여 **UI 검사 총 228개**다.
CTest **6/6 통과**, Python 도구 회귀 검사 **38개 통과**다.

| 대상 | Editor 검사 | 입력/드래그 variant | 실제 최종 결과 |
|---|---|---|---|
| Qt Quick | 19/19 | QTest key/pointer + native QML Drag/DropArea | Cube, (2.5,1,0), Save 3, drop 2 |
| Slint | 19/19 | Window dispatch + custom TouchArea 내부 drag gesture | Cube, (2.5,1,0), Save 3, drop 2 |
| Dear ImGui | 19/19 | IO event queue + native drag/drop payload delivery | Cube, (2.5,1,0), Save 3, drop 2 |
| RmlUi | 19/19 | Context 입력 + native drag:clone/dragdrop event | Cube, (2.5,1,0), Save 3, drop 2 |

각 대상에서 초기 dark, Cube 선택 dark, 드롭 완료 dark, 최종 light를 캡처했다.
**Editor 캡처 16장과 공통 색상 probe 64개**가 크기/색상 검사를 통과했다.
이번 전체 회귀 실행에는 Settings 8장과 Dashboard 24장도 있어 PNG **총 48장**을 보관했다.
네 frame의 공통 배경·pane·viewport 일부 색상 일치이며 전체 pixel equality를 뜻하지 않는다.

실행 증거:

- [CTest receipt](../../benchmarks/results/editor/2026-10-28/contracts-01.json), [전체 로그](../../benchmarks/results/editor/2026-10-28/contracts-01.log).
- [Editor 종합 결과](../../benchmarks/results/editor/2026-10-28/matrix-01/summary.json).
- 상세 검사: [Qt](../../benchmarks/results/editor/2026-10-28/matrix-01/qt-checks.json), [Slint](../../benchmarks/results/editor/2026-10-28/matrix-01/slint-checks.json), [ImGui](../../benchmarks/results/editor/2026-10-28/matrix-01/imgui-checks.json), [RmlUi](../../benchmarks/results/editor/2026-10-28/matrix-01/rmlui-checks.json).
- [Settings 회귀](../../benchmarks/results/editor/2026-10-28/settings-regression-01/summary.json), [Dashboard 회귀](../../benchmarks/results/editor/2026-10-28/dashboard-regression-01/summary.json).

## E1~E3 판정

| 항목 | 실제 확인 | 범위 |
|---|---|---|
| E1 pane/tree/Inspector | 실제 pane bounds, tree/console/placeholder label, pointer Cube 선택, Inspector 좌표, X=2.5 입력→C++ 갱신, Camera 전환→Cube 복귀 시 값 유지 | 고정 3-pane와 고정 깊이의 공통 tree |
| E2 Save | Ctrl+S 1회, toolbar 1회, drag 후 toolbar 1회; model과 표시 수가 정확히 1/2/3 | 내부 save receipt; 파일 저장 별도 |
| E3 drag/drop | Cube를 바깥에 놓으면 미수락, Camera→Scene 거부, Cube→Scene 두 번의 독립 gesture를 각각 한 번만 수락 | 내부 payload/target delivery; OS drag/drop 별도 |

드라이버는 실제 control을 클릭하고 Ctrl+A·문자 입력·Ctrl+S를 전달한다.
드래그도 press→threshold를 넘는 move→이동→release를 여러 host tick/frame에 나누어 전달한다.
verification 코드가 drop/save callback을 직접 호출해 결과를 만드는 방식은 사용하지 않는다.
최종 receipt에는 model/화면 selection, XYZ, model X, save 표시 수, drop 수와 source/target/parent를 남긴다.

**초기 parent가 이미 Scene이라는 점을 별도로 처리했다.** `parent==Scene`만으로 성공하지 않는다.
취소와 잘못된 payload 후 count가 0이어야 하고, 두 유효 gesture 후 count가 각각 1/2가 되어야 한다.
source=Cube, target=Scene과 Inspector의 편집 값 보존도 검사한다.
같은 부모에 대한 수락을 검증한 것이며, 다른 부모로의 구조 변경·재정렬·transform 보존까지 입증한 것은 아니다.

잘못된 Editor host의 13개 단계와 capture 실패 경로를 거부하는 C++ 검사,
기존 부모만 맞는 허위 증거·잘못된 source·취소 실패·미완료 결과를 거부하는 Python 검사를 추가했다.
fixture의 drop 계약 변경과 비유한 좌표도 거부한다. 기존 Settings/Dashboard 부정 검사도 유지했다.

## 구현 차이와 시각 검토

- Qt: QObject model과 QML control을 연결했다. 내부 Drag.source의 node ID와 DropArea를 검증한다.
  QWindow에는 QTest keyClicks overload가 없어 기존 Settings와 같은 QKeyEvent 문자열 입력을 사용한다.
  [첫 탐색 빌드 진단](../../benchmarks/results/editor/2026-10-28/build-attempt-01.log)은 원래 바이트로 보존했다.
  해당 빌드는 source hash/시작 milestone을 계측하지 않았으므로 생산성 trial로 집계하지 않는다.
- Slint: FocusScope 안에서 LineEdit 입력과 Ctrl+S를 연결했다. TouchArea의 pointer gesture와 target bounds를
  검증하는 custom variant다. 이 구현으로 Slint native drag/drop API의 지원 여부를 판정하지 않는다.
  pane bounds는 공개 layout 함수가 노출한 logical geometry이며 private 객체를 직접 계수한 값은 아니다.
- ImGui: 기존에 payload를 받아도 상태를 바꾸지 않던 부분을 실제 수락 receipt에 연결했다.
  각 node의 값을 분리하고, 편집 중인 버퍼와 선택이 바뀔 때의 갱신을 구분했다.
- RmlUi: native clone/dragdrop event에서 실제 drag element의 node ID를 검사한다.
  input change와 document key event를 통해 C++ 좌표·저장 receipt를 갱신한다.

공통 font는 시스템 Malgun Gothic 16px, Inspector 제목 24px, Console 20px이며 font 파일은 재배포하지 않는다.
기본 위젯의 여백·선택 강조·glyph metric·hover와 focus skin은 별도 variant다.
특히 ImGui 글자는 같은 명목 크기에도 상대적으로 작게 보이며, 각 viewport label의 baseline에도 차이가 있다.
본문 값과 control의 가독성을 시각 확인했지만 접근성 대비·보조 기술 합격 판정은 하지 않는다.

| 대상 | Cube 선택 dark | 최종 light |
|---|---|---|
| Qt | [선택](../../benchmarks/results/editor/2026-10-28/matrix-01/qt-selected-dark.png) | [최종](../../benchmarks/results/editor/2026-10-28/matrix-01/qt-final-light.png) |
| Slint | [선택](../../benchmarks/results/editor/2026-10-28/matrix-01/slint-selected-dark.png) | [최종](../../benchmarks/results/editor/2026-10-28/matrix-01/slint-final-light.png) |
| ImGui | [선택](../../benchmarks/results/editor/2026-10-28/matrix-01/imgui-selected-dark.png) | [최종](../../benchmarks/results/editor/2026-10-28/matrix-01/imgui-final-light.png) |
| RmlUi | [선택](../../benchmarks/results/editor/2026-10-28/matrix-01/rmlui-selected-dark.png) | [최종](../../benchmarks/results/editor/2026-10-28/matrix-01/rmlui-final-light.png) |

Slint의 입력 패턴은 공식 [FocusScope](https://docs.slint.dev/latest/docs/slint/reference/keyboard-input/focusscope/)와
[TouchArea](https://docs.slint.dev/latest/docs/slint/reference/gestures/toucharea/) 문서를 참고했다.
최신 문서만으로 pin의 기능을 추정하지 않고 고정 Slint 1.13.1 C++ compiler/runtime에서 위 동작을 확인했다.
RmlUi 방식은 고정 소스의 basic/drag sample과 Context event 구현을 확인하고 사용했다.

## 재현과 provenance

고정 dependency와 README의 네 competitor build를 준비한 interactive Windows desktop에서 실행한다.

```powershell
cmake --build out/competitors --config Release --parallel 2
ctest --test-dir out/competitors -C Release --output-on-failure
python tools/verify_editor.py --build out/competitors --configuration Release --compiler MSVC-19.44 --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --environment benchmarks/results/environments/windows-2026-10-27-hardware.json --output benchmarks/results/editor/my-new-run
```

각 실행 파일의 `--editor`는 수동 조작 화면, `--verify-editor <새 prefix>`는 자동 검증 모드다.
host 단독 실행에서는 Qt runtime 경로와 output 부모 디렉터리를 준비한다. wrapper는 이를 준비하고
기존 output 디렉터리를 거부한다. CTest는 매번 고유 하위 디렉터리를 만들어 이전 결과를 보존한다.

raw receipt는 실행 전/후 source/fixture/binary 해시, commit/dirty 상태, command, 종료 결과를 담는다.
이번 실행의 source/binary 변경은 없다. 기준 commit은 직전 `3a2b0d2`이며 이번 코드는 당시 미커밋이므로
source manifest와 함께 해석한다. CTest의 고유 output에서 JSON/PNG를 보관 경로로 그대로 복사했다.
receipt의 command는 원래 실행 경로다. PPM은 로컬, 손실 없는 PNG와 원시 JSON/로그는 Git에 보존한다.
환경은 Windows Release/MSVC 19.44, 2026-10-27 장비 inventory를 참조한다.

## 남은 범위와 다음 작업

Save는 내부 counter이며 파일 저장·undo/redo·문서 수명은 미구현이다. split은 이번 비교용 고정 3-pane다.
가변 splitter·docking·복잡한 tree·다중 선택·다른 부모로의 reparent·외부/OS drag/drop,
실제 texture/3D/video viewport, DPI/다중 모니터, OS 입력/IME/접근성, Linux/macOS는 별도다.
CPU/GPU·메모리·input-to-display·생산성은 미측정이다. process wall time으로 TTFI나 순위를 제시하지 않는다.

다음은 **P1-06~10의 M1 변경 trial 준비**다. 변경 전 commit·과제·시작/종료 milestone·실패 보존 방식을
먼저 고정하고 accent/spacing/font/card/error/component 변경을 수행한다.
현재까지의 탐색 구현 시간을 소급해 생산성 지표로 만들지 않는다. G1과 최종 아키텍처 선택도 계속 보류한다.
