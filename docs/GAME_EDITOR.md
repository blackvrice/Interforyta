# P9-04 Game Editor·씬/자산/속성

Game Editor는 `GraphicsUI::Core`와 [Dock](DOCKING.md), `TreeView`, `ListView`를 사용하는 독립 전문 앱 예제다. Scene의 객체 ID와 편집 개정을 Hierarchy·Scene Viewport·Inspector·Asset Browser·Console 다섯 패널에 연결한다.

## 빌드와 실행

```powershell
cmake -S . -B out/game-editor -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON
cmake --build out/game-editor --config Release --target gui_game_editor_demo gui_game_editor_win32
ctest --test-dir out/game-editor -C Release -R '^game_editor_(demo|win32)_contracts$' --no-tests=error --output-on-failure
& ./out/game-editor/examples/game-editor/Release/gui_game_editor_win32.exe --layout "$PWD/out/game-editor/workspace.layout"
```

단일 구성 Ninja에서는 구성 시 `-DCMAKE_BUILD_TYPE=Release`로 지정하고 실행 파일 경로에서 `Release` 디렉터리를 뺀다. Linux·macOS는 `gui_game_editor_demo`로 도메인과 Core의 계약을 검증할 수 있다. 설치 Core 소비자에 대해서는 `cmake --install ... --component Core` 후 `cmake -S examples/game-editor`와 `CMAKE_PREFIX_PATH`로 별도 빌드한다.

## 조작

| 조작 | 동작 |
| --- | --- |
| Hierarchy의 화살표·객체 이름 | 하위 항목 펼침/접기·씬 객체 선택 |
| Hierarchy에서 Shift+클릭 | 현재 선택한 객체를 클릭한 객체 아래로 재배치 |
| Hierarchy의 **+ Group** 또는 Insert | 선택한 객체 아래 그룹 생성 |
| Scene의 객체 마커 클릭 | 객체 선택, 접힌 계층의 선택 경로 표시 |
| Inspector의 X/Y/Z +−, Visible | 로컬 좌표 변경 또는 객체의 가시성 변경. 하위 객체의 월드 상태도 갱신 |
| Assets에서 자산 선택, **Create child** | 현재 선택한 객체 아래 같은 종류의 객체 생성 및 선택 |
| Assets의 **Assign asset** | 선택한 객체에 같은 종류의 자산 적용 |
| Delete, Inspector의 **Delete subtree** | 선택한 객체와 하위 트리 삭제. 선택이 제거되면 부모를 선택 |
| 각 목록의 휠, Hierarchy의 위/아래 방향키 | 행 스크롤, 보이는 객체 사이 선택 이동 |
| 탭·분할선 드래그, F2 / F5 | 패널 배치 편집·분리와 `--layout`으로 지정한 Dock 저장·복원 |

Console은 성공한 씬 변경의 개정 번호와 객체 이름을 표시한다. 부적합한 자산이나 순환 재배치는 문구로 알려주며 기존 개정과 씬을 보존한다.

## 씬과 동기화 계약

씬은 하나의 루트와 안정적인 증가 ID, 부모 ID, 객체 유형(Group·Mesh·Light·Camera), 선택적 자산 ID, 정수 XYZ 로컬 좌표, 가시성을 가진다. 루트 편집은 거부하며 이름은 최대 128바이트의 올바른 UTF-8을 사용한다. 깊이는 32, 엔티티 수는 16,384, 로컬 좌표는 ±4,096으로 제한한다. 월드 좌표는 부모부터의 평행 이동 합이며 모든 조상의 가시성을 반영한다.

`Scene`은 편집을 검증하고 한 개정을 발행한다. `Session`은 구조가 바뀔 때만 `TreeView` 모델을 새로 게시하고, 선택과 Console 키를 같은 개정에 맞춘다. 속성 편집 시 계층의 행을 재구성할 필요가 없다. Viewport와 Inspector는 현재 모델에서 직접 데이터를 얻으며 패널을 분리해도 동일한 세션을 사용한다. Console은 최신 128개 변경을 보유한다.

Scene Viewport는 자산의 색과 객체 위치를 표현하는 2D 도식이며, 격자와 마커는 GDI로 그린다. Node Graph 및 실제 외부 3D 렌더러 통합은 P9-05다. F2/F5는 Dock 배치의 저장·복원이고 실제 씬 편집 내용은 이 데모의 실행 중 메모리에 유지된다.

## 검증

8,194개 엔티티에 대한 계층을 펼친 상태로 2,048개 임의 구간을 조회했다. 각 구간에서 10개 행의 안정 ID와 깊이를 독립 기준과 비교하고, 마지막 엔티티를 루트로 재배치한 뒤 원래의 대규모 하위 트리를 삭제했다. 순환·깊이·자산·UTF-8 거부, 128개 Console 상한과 선택 복구도 검사했다.

자동 Win32 검증에서는 실제 숨긴 창의 125%·200% DPI에 입력 메시지를 전달했다. GDI 픽셀로 Hierarchy·Inspector·Scene·Console의 변경을 확인했고, 200% 분리 Inspector가 편집한 내용이 같은 모델에 남았다. Dock 파일을 저장하고 복원해도 씬 개정과 선택이 유지됐다.

Windows x64 Release 회귀 102/102, AddressSanitizer 7/7, Core 설치 패키지 독립 데모 2/2가 통과했다. 세 빌드에서 같은 Dock 파일을 저장했다. [검증 기록 및 저장 파일](../benchmarks/results/phase9/2026-11-26/game-editor-01/manifest.json)
