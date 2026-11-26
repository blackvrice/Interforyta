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

기본 실행의 Preview는 샘플 상태에 따른 색상 사각형을 표시한다. Audio의 미터는 샘플 자산에 정의된 기준 레벨에 gain·mute·solo를 적용한다. 실제 영상을 보려면 아래의 `--video` 모드를 사용한다.

## 검증

8개 트랙에 클립 100,000개를 삽입했다. 한 번에 12,500개를 이동하고 4,096개를 트리밍한 뒤 2,048개를 삭제했다. 각 트랙 전체와 개별 구간 2,048개에서 클립의 모든 필드를 독립 기준 구현과 대조했다. 구간별 가시 클립은 최대 10개였다. 기록된 시간은 1회 실행의 작업별 CPU 측 경과 시간이다.

숨긴 실제 Win32 창에 125% DPI와 입력 메시지를 보내 클립 이동·트리밍·다중 선택·스크럽·줌, 효과·믹서·라이브러리, 분리 창 저장·복원을 검증했다. 오프스크린 GDI 출력에서 Timeline과 Preview 색, Inspector 시간 필드의 갱신을 확인했다. Windows x64 Release 전체 회귀 86/86, AddressSanitizer 5/5, 설치 Core 독립 빌드 2/2가 통과했고 세 빌드의 Dock 저장 파일이 동일했다. [실행 결과와 검증 자료](../benchmarks/results/phase9/2026-11-26/media-editor-01/manifest.json)

## P9-03 실제 비디오 Preview

Windows에서 `GUI_BUILD_SDK_ADAPTER=ON`을 함께 켜면 Media Editor에 실제 영상 경로가 포함된다. 빌드는 [검증한 GraphicsSDK 스냅샷](GRAPHICSSDK_COMPATIBILITY.md)을 사용한다.

```powershell
cmake -S . -B out/media-video -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/media-video --config Release --target gui_media_editor_win32
ctest --test-dir out/media-video -C Release -R '^sdk_media_editor_warp_video$' --no-tests=error --output-on-failure
& ./out/media-video/examples/media-editor/Release/gui_media_editor_win32.exe --video 'D:/media/sample.mp4' --layout "$PWD/out/media-video/workspace.layout"
```

`--video`는 로컬 영상 파일을 데모의 **Harbor** 자산에 연결한다. 눈금이나 방향키로 플레이헤드를 옮기면 클립의 원본 시작 위치와 편집 위치를 바탕으로 해당 프레임을 읽는다. Preview 영역은 원본의 가로세로 비율을 유지한다. 분리 창으로 옮겨도 현재 영상 텍스처가 유지된다. 파일 오류, 디코딩 대기, 연결되지 않은 자산과 끝난 원본은 Preview 문구로 표시한다. 하드웨어 대신 WARP를 사용하려면 `--warp`를 붙인다.

Media Foundation Source Reader는 작업 스레드에서 RGB32 샘플을 얻는다. 샘플의 부호 있는 행 간격과 버퍼 크기를 검증한 뒤 위에서 아래로 배치된 RGBA8 바이트를 만들고 선택한 색 효과를 적용한다. 작업 중인 요청 하나와 가장 최근에 대기한 요청 하나를 유지하며, 후속 요청이 도착하면 이전 결과를 게시하지 않는다. [Source Reader 사용법](https://learn.microsoft.com/en-us/windows/win32/medfound/processing-media-data-with-the-source-reader) · [영상 행 간격 계약](https://learn.microsoft.com/en-us/windows/win32/medfound/mf-mt-default-stride-attribute)

UI 스레드는 `uploadViewport()`로 바이트를 복사하고 동일 D3D12 큐에서 텍스처를 샘플링한다. 업로드와 화면 합성은 제출 순서로 정렬된다. 스테이징 버퍼와 교체된 기존 텍스처는 각 GPU 제출이 끝날 때까지 SDK가 보유한다. 크기 변경과 분리·재도킹 시 이전 표면 티켓을 폐기하며, 앱은 자식 HWND를 파괴하기 전에 스왑체인을 분리한다. [Viewport API](SDK_RENDERER.md#win32-settings와-viewport)

지원 범위는 데모 타임라인의 SDR 프레임 스크럽과 최대 4096×4096 디코딩이다. 데모의 클립 길이는 샘플 편집을 유지하며 실제 원본 끝에서는 빈 프레임을 표시한다. Audio는 모의 믹서이고 디코딩된 영상을 읽는 경로는 CPU 버퍼를 거쳐 GPU로 올린다. 재생 속도와 실제 화면 표시 지연은 측정 범위 밖이다.

WARP와 NVIDIA GeForce GTX 1660 SUPER에서 숨긴 Win32 창으로 검증했다. 각 실행에서 H.264로 인코딩한 색상 패턴, 레터박스, 역순으로 회수한 두 프레임의 픽셀과 리사이즈·분리·재도킹을 확인했다. 어댑터별 212,930픽셀을 비교했으며 D3D12 검증 오류는 0건이었다. [실행 기록](../benchmarks/results/phase9/2026-11-26/media-video-01/manifest.json) · [실제 검증에 사용한 H.264 파일](../benchmarks/results/phase9/2026-11-26/media-video-01/hardware-fixture.mp4)
