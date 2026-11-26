# P9-02 Media Editor·타임라인

Media Editor는 `GraphicsUI::Core`와 [Dock 작업 공간](DOCKING.md)을 사용하는 독립 예제다. Library의 샘플 자산, Preview, Inspector, Effects, Audio, Timeline 패널을 연결한다. 타임라인과 믹서 모델은 예제 코드에 둔다.

## 빌드와 실행

```powershell
cmake -S . -B out/media-editor -DGUI_BUILD_CORE_EXAMPLES=ON -DBUILD_TESTING=ON
cmake --build out/media-editor --config Release --target gui_media_editor_demo gui_media_editor_win32
ctest --test-dir out/media-editor -C Release -R '^media_editor_(demo|win32)_contracts$' --no-tests=error --output-on-failure
& ./out/media-editor/examples/media-editor/Release/gui_media_editor_win32.exe --layout "$PWD/out/media-editor/workspace.layout"
```

Ninja 단일 구성에서는 `--config Release` 대신 구성 시 `-DCMAKE_BUILD_TYPE=Release`를 지정하고 실행 파일 경로에서 `Release` 디렉터리를 뺀다. Linux·macOS 빌드에서는 `gui_media_editor_demo`로 모델과 Dock 계약을 실행할 수 있다. 설치 검증은 Core만 `cmake --install … --component Core`로 설치하고, `cmake -S examples/media-editor`에서 `CMAKE_PREFIX_PATH`를 설치 경로로 설정한다.

## 조작

| 조작 | 동작 |
| --- | --- |
| Library에서 자산 선택 후 **Add at playhead** | 플레이헤드에서 전체 클립을 수용하는 첫 번째 같은 종류 트랙에 추가 |
| 타임라인 눈금 클릭·드래그 | 플레이헤드 이동, Preview와 Audio 미터 갱신 |
| 클립 본문 드래그 | 시작 프레임과 트랙 변경 |
| 클립 좌우 가장자리 드래그 | 시작 또는 끝 트리밍, 왼쪽 변경은 원본 시작 프레임에도 반영 |
| Shift+클릭, Delete | 다중 선택 토글, 선택한 클립 삭제 |
| 휠, Ctrl+휠, Shift+휠 | 수평 이동, 포인터 기준 확대·축소, 표시 트랙 이동 |
| Home, 좌우 방향키 | 타임라인 시작으로 이동, 플레이헤드를 한 프레임씩 이동 |
| Effects, Audio 탭 | 선택한 비디오 클립의 미리보기 색 변경, 오디오 트랙의 gain·mute·solo 설정 |
| 탭·분할선 드래그, F2 / F5 | Dock 구성 편집·분리, `--layout`에 지정한 작업 공간 저장·복원 |

Inspector는 가장 최근에 선택한 클립의 자산·트랙·시작·길이·원본 시작·효과를 표시한다. Escape와 캡처 손실은 진행 중인 드래그를 취소한다. F2/F5의 저장 대상은 Dock 배치이며, 타임라인 편집 상태는 실행 중 메모리에 유지된다.

## 모델과 범위

모델은 30fps 정수 프레임과 반열린 구간 `[start, end)`를 사용한다. 트랙은 비디오와 오디오를 구분한다. 클립은 안정 ID로 조회하며 트랙별 시작 프레임 인덱스에서 화면과 겹치는 구간만 읽는다. 한 트랙에서 두 클립은 인접할 수 있다. 여러 클립을 옮길 때 모든 대상 시간·트랙·충돌을 먼저 검사해 하나라도 실패하면 기존 클립과 인덱스를 그대로 유지한다.

Preview는 샘플 상태에 따른 색상 사각형을 표시한다. Audio의 미터는 샘플 자산에 정의된 기준 레벨에 gain·mute·solo를 적용한다. 실제 GPU 텍스처와 디코딩은 P9-03에서 연결한다.

## 검증

8개 트랙에 클립 100,000개를 삽입했다. 한 번에 12,500개를 이동하고 4,096개를 트리밍한 뒤 2,048개를 삭제했다. 각 트랙 전체와 개별 구간 2,048개에서 클립의 모든 필드를 독립 기준 구현과 대조했다. 구간별 가시 클립은 최대 10개였다. 기록된 시간은 1회 실행의 작업별 CPU 측 경과 시간이다.

숨긴 실제 Win32 창에 125% DPI와 입력 메시지를 보내 클립 이동·트리밍·다중 선택·스크럽·줌, 효과·믹서·라이브러리, 분리 창 저장·복원을 검증했다. 오프스크린 GDI 출력에서 Timeline과 Preview 색, Inspector 시간 필드의 갱신을 확인했다. Windows x64 Release 전체 회귀 86/86, AddressSanitizer 5/5, 설치 Core 독립 빌드 2/2가 통과했고 세 빌드의 Dock 저장 파일이 동일했다. [실행 결과와 검증 자료](../benchmarks/results/phase9/2026-11-26/media-editor-01/manifest.json)
