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

1. `enumerateAdapters(Backend::d3d12)`로 장치의 종류와 backend에 종속된 ID를 조회한다. `Renderer::create()`의 기본값은 하드웨어 D3D12다. 소프트웨어 WARP는 `adapter_class = AdapterClass::software`로 지정한다. 특정 장치는 현재 목록에서 얻은 ID를 `exact_adapter`에 넣어 지정한다. 장치가 해당 종류·ID와 일치하고 정점 입력 및 RGBA8 화면 밖 출력이 가능한지 생성 시 확인한다.
2. `selection()`으로 실제 경로와 장치, 지원 기능 및 SDK 빌드 fingerprint를 확인한다. `render(list, target)`은 생성 스레드에서 호출한다. D3D12는 펜스 완료 후 SDK의 행 피치를 적용해 행 우선 RGBA8 픽셀을 반환한다. 대상의 크기와 RGBA8 초기 색을 프레임마다 지정할 수 있다.
3. GPU 경로에서 정수 경계의 불투명 사각형, 겹침 순서, 중첩 사각형 클립과 대상 경계를 지원한다. 재생 과정에서 출력이 없는 명령은 건너뛴다. 글자, 반투명 사각형, 소수점 경계, 기타 대상 포맷, 창 표시는 구분 가능한 오류를 반환한다.

명시적으로 `Fallback::mock`을 지정한 호출자는 지원되지 않는 백엔드·장치 종류·기능에 대해 생성 시 Mock을 받을 수 있다. 정확한 장치 지정, validation 활성화, 창 표시 요청은 생성 시 해당 조건의 오류를 반환한다. 이미 선택된 GPU의 특정 프레임에 미지원 명령이나 포맷이 있으면 `MockOutput`에 Core 렌더 기록과 이유를 담는다. Core 원본 클립을 보존하는 기록이며 픽셀은 생성하지 않는다. 다음 지원 프레임은 같은 GPU에서 처리한다. 잘못된 인수나 스레드, 장치 손실, 타임아웃, 메모리 부족 등은 오류로 전달한다.

## P5-01 검증

| 실행 | 확인 결과 |
|---|---|
| Windows D3D12 WARP · Microsoft Basic Render Driver | 전체 RGBA 652픽셀 일치 |
| Windows D3D12 · NVIDIA GeForce GTX 1660 SUPER | 전체 RGBA 652픽셀 일치 |
| 같은 하드웨어에서 SDK validation 활성화 | 전체 RGBA 465픽셀 일치, validation 오류 0건 |
| Windows Release 회귀 | Core 9개, 제품 Mock 및 pin 검사 2개, 기존 SDK probe·렌더러 및 pin 검사 5개 통과 |
| Windows ASan · Core 독립 설치 | ASan Mock 1개와 설치 Core 외부 소비자·예제 4개 통과 |

첫 호스팅 실행에서 Linux·macOS의 Git 줄바꿈 기본값으로 만든 스냅샷을 고정 해시 검사가 거부했다. 안정 내보내기 명령에 기존 CRLF 설정을 적용한 뒤 LF 기본값에서 내보낸 파일 30개와 아카이브 해시가 기존 스냅샷과 일치했다. 새 사본으로 Windows Mock·WARP·pin 검사를 다시 통과했다. [내보내기 재검증 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-portable-export-02.json) · [수정 후 호스팅 실행](https://github.com/blackvrice/GraphicsUI/actions/runs/45385481266)

로컬 실행은 화면 밖 픽셀 정확성을 확인했다. 범용 인덱스·텍스처 업로드, 반투명·텍스트, GPU 성능, swapchain·실제 표시, in-flight 프레임과 제품 장치 손실 복구는 후속 작업에서 검증한다. Linux와 macOS의 호스팅 작업은 Mock 및 안정 pin 계약을 빌드·실행한다. Vulkan·Metal GPU 경로는 후속 검증 범위다. [실행 원자료](../benchmarks/results/phase5/2026-11-24/sdk-adapter-01/summary.json) · [다음 작업 P5-02](ROADMAP_STATUS.md#p5-02)
