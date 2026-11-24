# GraphicsSDK 렌더 어댑터

`GraphicsUI::SdkRenderer`는 고정 GraphicsSDK의 공개 C++ API를 사용하는 선택형 빌드 타깃이다. 애플리케이션은 `<graphics-ui/sdk/renderer.hpp>`를 포함하고 타깃을 링크한다. 공개 인터페이스는 Core의 불변 `DisplayList`와 어댑터 전용 타입을 사용한다. Core 설치 패키지는 SDK 없이 사용할 수 있다. 어댑터의 설치와 배포는 Phase 10에서 추적한다.

## 빌드와 실행

GraphicsUI 루트에서 실행한다. 로컬 SDK 체크아웃은 고정 커밋 객체를 포함해야 한다. `prepare_sdk.py`는 그 커밋에서 빌드 파일을 별도 경로로 내보낸다.

```powershell
python tools/prepare_sdk.py D:/source/GraphicsSDK --destination .deps/sdk-stable-verified
cmake -S . -B out/sdk-adapter -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/sdk-adapter --config Release --target gui_sdk_adapter_tests
ctest --test-dir out/sdk-adapter -C Release -R '^sdk_adapter_' --no-tests=error --output-on-failure
```

이미 검증된 같은 스냅샷이 있으면 내보내기 단계를 생략한다. 다른 경로는 `GUI_SDK_SOURCE`로 지정한다. 기본 pin은 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`이고 구성 단계에서 빌드 입력 30개의 SHA-256을 검사한다. 제품 어댑터는 호환성 모드와 변조된 스냅샷을 거부한다. [SDK 호환성 정책](GRAPHICSSDK_COMPATIBILITY.md)

Windows CTest는 Mock, pin 거부, WARP 픽셀을 검사한다. Visual Studio 기본 generator로 빌드했다면 로컬 하드웨어와 SDK validation을 각각 실행할 수 있다.

```powershell
& ./out/sdk-adapter/Release/gui_sdk_adapter_tests.exe --hardware
& ./out/sdk-adapter/Release/gui_sdk_adapter_tests.exe --validation
```

## 선택과 출력

1. `enumerateAdapters(Backend::d3d12)`로 장치의 종류와 backend에 종속된 ID를 조회한다. `Renderer::create()`의 기본값은 하드웨어 D3D12다. 소프트웨어 WARP는 `adapter_class = AdapterClass::software`로 지정한다. 특정 장치는 현재 목록에서 얻은 ID를 `exact_adapter`에 넣어 지정한다. 장치의 종류·ID, 인덱스 드로우, RGBA8 화면 밖 출력과 텍스처 바인딩 지원을 생성 시 확인한다.
2. `selection()`으로 실제 경로와 장치, 지원 기능 및 SDK 빌드 fingerprint를 확인한다. `render(list, target)`은 생성 스레드에서 호출한다. D3D12는 펜스 완료 후 SDK의 행 피치를 적용해 행 우선 RGBA8 픽셀을 반환한다. 대상의 크기와 RGBA8 초기 색을 프레임마다 지정할 수 있다.
3. GPU 경로에서 정수 경계의 불투명 사각형, 겹침 순서, 중첩 사각형 클립과 대상 경계를 지원한다. 재생 과정에서 출력이 없는 명령은 건너뛴다. 글자, 반투명 사각형, 소수점 경계, 기타 대상 포맷, 창 표시는 구분 가능한 오류를 반환한다.

명시적으로 `Fallback::mock`을 지정한 호출자는 지원되지 않는 백엔드·장치 종류·기능에 대해 생성 시 Mock을 받을 수 있다. 정확한 장치 지정, validation 활성화, 창 표시 요청은 생성 시 해당 조건의 오류를 반환한다. 이미 선택된 GPU의 특정 프레임에 미지원 명령이나 포맷이 있으면 `MockOutput`에 Core 렌더 기록과 이유를 담는다. Core 원본 클립을 보존하는 기록이며 픽셀은 생성하지 않는다. 다음 지원 프레임은 같은 GPU에서 처리한다. 잘못된 인수나 스레드, 장치 손실, 타임아웃, 메모리 부족 등은 오류로 전달한다.

## 인덱스 지오메트리와 RGBA8 텍스처

`Renderer::renderGeometry(GeometryView, OffscreenTarget)`는 좌상단 기준의 픽셀 정점과 32비트 인덱스로 된 삼각형 목록을 그린다. `selection().capabilities`의 `indexed_geometry`와 `rgba8_texture_upload`에서 지원 기능을 조회한다. 정점과 인덱스의 span은 호출이 끝날 때까지 유효해야 한다. 빈 정점·인덱스 목록은 대상을 초기 색으로 채운다. 유효한 지오메트리를 Mock에 요청하면 `unsupported_capability`를 반환한다.

```cpp
const std::array<graphics_ui::sdk::GeometryVertex, 3> vertices{{
    {1, 1}, {9, 1}, {1, 8},
}};
const std::array<std::uint32_t, 3> indices{0, 1, 2};
auto image = renderer.renderGeometry({vertices, indices, {}}, {13, 8});
```

선택한 `TextureView`는 RGBA8 크기, `row_stride_bytes`, 읽기 전용 바이트 span을 받는다. 첫 바이트는 왼쪽 위 픽셀의 R 채널이다. 행 간격은 최소 `width * 4`바이트이고 4바이트 단위다. 마지막 행의 픽셀까지 데이터가 필요하며 마지막 행 뒤의 패딩은 생략할 수 있다. UV는 0~1이고 점 샘플링을 사용한다. 셰이더는 정점 색과 텍스처의 RGBA를 곱해 대상에 그대로 기록한다. 원본 알파와 대상 알파의 합성은 P5-03 작업이다.

어댑터는 인덱스 범위와 개수, 정점 위치·UV, 포맷·크기·행 간격·바이트 용량을 제출 전에 확인한다. 업로드와 읽기에서는 고정 SDK가 반환한 행 피치를 사용한다. 기존 `render(DisplayList, target)`의 사각형도 같은 인덱스 제출 경로를 사용하며 기존 겹침 순서와 클립을 유지한다.

## P5-01 검증

| 실행 | 확인 결과 |
|---|---|
| Windows D3D12 WARP · Microsoft Basic Render Driver | 전체 RGBA 652픽셀 일치 |
| Windows D3D12 · NVIDIA GeForce GTX 1660 SUPER | 전체 RGBA 652픽셀 일치 |
| 같은 하드웨어에서 SDK validation 활성화 | 전체 RGBA 465픽셀 일치, validation 오류 0건 |
| Windows Release 회귀 | Core 9개, 제품 Mock 및 pin 검사 2개, 기존 SDK probe·렌더러 및 pin 검사 5개 통과 |
| Windows ASan · Core 독립 설치 | ASan Mock 1개와 설치 Core 외부 소비자·예제 4개 통과 |

첫 호스팅 실행에서 Linux·macOS의 Git 줄바꿈 기본값으로 만든 스냅샷을 고정 해시 검사가 거부했다. 안정 내보내기 명령에 기존 CRLF 설정을 적용한 뒤 LF 기본값에서 내보낸 파일 30개와 아카이브 해시가 기존 스냅샷과 일치했다. 새 사본으로 Windows Mock·WARP·pin 검사를 다시 통과했다. [내보내기 재검증 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-portable-export-02.json) · [수정 후 호스팅 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45385481266)

P5-01 실행은 화면 밖 사각형의 픽셀 정확성을 확인했다. Linux와 macOS의 호스팅 작업은 Mock 및 안정 pin 계약을 빌드·실행한다. Vulkan·Metal GPU 경로는 후속 검증 범위다. [P5-01 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-01/summary.json)

## P5-02 검증

| 실행 | 확인 결과 |
|---|---|
| Windows D3D12 WARP 및 GTX 1660 SUPER | 새 지오메트리 각각 712픽셀, 기존 Core 사각형 각각 652픽셀 일치 |
| GTX 1660 SUPER · SDK validation | 새 지오메트리 712픽셀과 기존 Core 사각형 465픽셀 일치, validation 오류 0건 |
| Mock 및 각 GPU 경로 | 인덱스, 포맷, 행 간격·정렬, 용량 등 18개 잘못된 입력을 거부했고 GPU에서는 이어서 정상 출력을 확인 |
| Release · ASan · Core 설치 | Release 회귀 17개, ASan Mock·WARP 2개, SDK 없는 설치 Core 소비자·예제 4개 통과 |

텍스처 테스트는 3×2의 조밀한 행과 패딩된 행, 256바이트를 넘는 65×3 텍스처의 행 피치 경계, 마지막 행 뒤 패딩 생략과 정점 색 곱을 대조했다. 단색 삼각형과 전체 초기화 프레임도 검사했다. 첫 전체 빌드에서 MSVC가 고정 SDK 파일을 컴파일하며 C1001을 반환했다. 새 출력 폴더에서 SDK 타깃을 먼저 단독 빌드한 뒤 동일한 Release 최적화로 전체 검증을 완료했다. [P5-02 실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-geometry-01/summary.json)

다음 작업은 반투명 source-over, 중첩 클립과 DPI 변환을 검증하는 P5-03이다. [작업별 상태](ROADMAP_STATUS.md#p5-03)
