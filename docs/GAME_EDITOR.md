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

기본 Scene Viewport는 자산의 색과 객체 위치를 표현하는 2D 도식이며, 격자와 마커는 GDI로 그린다. F2/F5는 Dock 배치의 저장·복원이고 실제 씬 편집 내용은 이 데모의 실행 중 메모리에 유지된다.

## 검증

8,194개 엔티티에 대한 계층을 펼친 상태로 2,048개 임의 구간을 조회했다. 각 구간에서 10개 행의 안정 ID와 깊이를 독립 기준과 비교하고, 마지막 엔티티를 루트로 재배치한 뒤 원래의 대규모 하위 트리를 삭제했다. 순환·깊이·자산·UTF-8 거부, 128개 Console 상한과 선택 복구도 검사했다.

자동 Win32 검증에서는 실제 숨긴 창의 125%·200% DPI에 입력 메시지를 전달했다. GDI 픽셀로 Hierarchy·Inspector·Scene·Console의 변경을 확인했고, 200% 분리 Inspector가 편집한 내용이 같은 모델에 남았다. Dock 파일을 저장하고 복원해도 씬 개정과 선택이 유지됐다.

Windows x64 Release 회귀 102/102, AddressSanitizer 7/7, Core 설치 패키지 독립 데모 2/2가 통과했다. 세 빌드에서 같은 Dock 파일을 저장했다. [검증 기록 및 저장 파일](../benchmarks/results/phase9/2026-11-26/game-editor-01/manifest.json)

## P9-05 Node Graph와 3D Viewport

기존 5개 패널의 저장 파일을 사용할 때는 기본 모드를 실행한다. 새 6개 패널 작업 공간은 별도 저장 파일을 사용한다.

```powershell
& ./out/game-editor/examples/game-editor/Release/gui_game_editor_win32.exe --graph --layout "$PWD/out/game-editor/graph.layout"
cmake -S . -B out/game-3d -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/game-3d --config Release --target gui_game_editor_win32 gui_game_graph_demo
& ./out/game-3d/examples/game-editor/Release/gui_game_editor_win32.exe --3d --layout "$PWD/out/game-3d/workspace.layout"
```

SDK를 연결하지 않은 `--graph` 모드에서도 Node Graph를 사용할 수 있다. `--3d`는 고정 GraphicsSDK의 D3D12 깊이 Viewport를 사용하며, 소프트웨어 GPU는 `--warp`로 지정한다.

Node Graph는 100×100 격자에 고정된 ID와 동쪽·남쪽 연결을 가진 10,000개 노드, 19,800개 연결의 샘플이다. 노드 클릭으로 선택하고 드래그로 팬, 휠로 포인터 중심 줌을 수행한다. Home은 화면 변환을 초기화한다. 가시 영역과 바로 앞 연결 셀만 조회해 화면에 그리며, 선택은 스크롤 후에도 유지한다. 그래프 연결 편집은 샘플 범위 밖이다.

3D Scene은 공유 씬의 월드 좌표·가시성·자산 색을 반영하는 큐브 메시를 생성한다. 카메라 좌표를 동차 클립 좌표로 변환해 D32 깊이 버퍼에 실제 렌더링한다. 클릭하면 투영과 같은 카메라의 광선으로 가장 가까운 큐브를 선택하며, 드래그는 카메라 궤도 회전, 휠은 거리 조절이다. Home은 카메라를 초기화한다. 선택된 객체는 색을 강조한다. 자산의 실제 파일 메시 로더와 재질 편집은 포함하지 않는다.

Win32 Dock 호스트는 패널과 캡처를 기준으로 Graph·Scene 입력을 분배한다. 캡처 손실은 진행 중 팬·궤도 회전을 취소한다. 3D Viewport의 자식 HWND는 입력을 가로채지 않으며, 그래프만 조작할 때 씬과 카메라가 그대로면 GPU 제출을 생략한다. 창 크기 변경과 분리·재도킹에서는 이전 스왑체인 티켓을 폐기하고 텍스처 세대와 소유권을 SDK 계약으로 관리한다. [깊이 Viewport API](SDK_RENDERER.md#win32-settings와-viewport)

검증은 720×400 논리 영역, 1배 줌에서 1,024개 위치의 노드와 연결 목록을 전체 기준 순회와 비교했다. 최대 25개 노드가 보였고 최대 36개 후보 셀을 조회했다. 숨긴 Win32 작업 공간의 125% DPI에서 Graph 조작과 카메라 입력 분리를 확인했다. WARP 및 NVIDIA GeForce GTX 1660 SUPER에 앞·뒤 삼각형을 역순으로 제출해 64×48의 GPU 출력 전체를 대조했으며, 실제 Scene에서 3,787개의 배경 아닌 픽셀과 피킹 대상의 색·카메라 이동을 확인했다. 두 어댑터의 D3D12 검증 오류는 0건이었다.

Windows x64 Release 회귀 105/105, AddressSanitizer 11/11, Core 설치 패키지 독립 데모 4/4가 통과했다. 새 Graph 저장 파일이 세 빌드에서 일치했고 기본 5개 패널 저장 파일도 P9-04의 검증 파일과 일치했다. [검증 결과와 저장 파일](../benchmarks/results/phase9/2026-11-26/game-graph-3d-01/manifest.json)
