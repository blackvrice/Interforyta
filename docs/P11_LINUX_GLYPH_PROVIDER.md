# P11-05 — 선택형 Linux native glyph atlas

2026-11-29 후속 개발. [이전 Vulkan renderer 검증](P11_VULKAN_RENDERER.md)과 SDK 안정 pin은 유지한다. Linux 회색조 glyph provider를 구현하고 실제 Vulkan software 및 독립 CPU reference로 검증했다. Linux 물리 GPU/native desktop 실기 수용은 아직 미완료이므로 P11-05 전체를 완료 처리하지 않는다.

## 구현 계약

- Linux SDK renderer에만 `GUI_ENABLE_LINUX_GLYPHS=ON`을 opt-in 한다. 기본 OFF에서는 기존 명시적 glyph 미지원 계약을 유지한다. 다른 OS 또는 SDK adapter를 비활성화한 구성에서는 ON을 거부한다. Core와 공개 C++ 헤더에 Pango/FreeType 타입을 노출하지 않는다.
- PangoFT2 font map/context는 96 DPI, absolute font size에 실제 renderer의 DPI scale을 적용한다. 등록한 system family를 검색하고 UTF-8을 검증한다. Pango의 native visual runs, glyph offsets, baseline, fallback, bidi, ligature를 이용한다. 명시 줄바꿈을 수용하되 자동 줄바꿈 없이 기존 DrawText clip을 유지한다.
- 실제 shaped font object에 강한 참조를 보유해 같은 주소의 다른 font가 기존 atlas entry와 결합하지 않게 한다. 실제 glyph ID와 font identity로 캐시한다. C callback에서 C++ 예외가 ABI를 넘지 않는다.
- PangoFT2가 생성한 8-bit coverage의 실제 nonzero 범위를 기존 RGBA8 atlas(256px, 최대 32페이지)에 보관한다. nominal ink metrics 바깥의 hinting coverage를 4px guard에 받아 crop하고 guard가 찰 경우 오류를 반환한다. 동일 glyph를 이동해도 atlas를 재사용하고 reset 시 CPU mask·GPU texture를 해제하며 등록 family와 누적 통계를 보존한다.
- 기존 geometry, clipping, GPU source-over, upload, fence 경로를 변경하지 않는다. 등록되지 않은 family, 잘못된 UTF-8, embedded NUL, 한도를 넘는 glyph 등은 오류로 거부한다. 색 글꼴/글리프는 grayscale로 위장하지 않고 명시적 unsupported 오류로 반환한다. 신규 portable color glyph, caret/cluster hit test와 IME/selection 편집은 P13-06 확장 범위다.

## 의존성 및 격리 환경

PangoFT2는 Linux의 system package를 선택적으로 동적 링크한다. CMake는 pkg-config의 `pangoft2>=1.50`을 요구하며 실제 검증 버전은 1.52.1이다. [공식 PangoFT2 API](https://docs.gtk.org/PangoFT2/) · [glyph raster 함수](https://docs.gtk.org/PangoFT2/func.render.html) · [FontMap family discovery](https://docs.gtk.org/Pango/method.FontMap.get_family.html). Pango의 LGPL-2.1-or-later 및 다른 의존성/글꼴의 배포판 고지는 원자료 ZIP에 보관한다. 현재 소스는 API만 사용하며 Pango/FreeType 소스 또는 라이브러리·글꼴 파일을 제품에 복사하거나 배포하지 않는다. 별도 제품 배포 검토는 P19에 해당한다. 기존 경쟁 후보 FreeType 고정 revision과 안정 SDK pin은 변경하지 않았다.

| 항목 | 실제 검증 입력 |
|---|---|
| 배포판/도구 | Ubuntu 24.04.5 LTS, GCC 13.3, Ninja, CMake 3.28.3 |
| container image | `graphicsui-linux-glyph-validation:20261128`, sha256:d0136510a40477b79f7167fa596aa5f5c02dca87626b2b5670ff7e662ef8570f |
| Pango / PangoFT2 | 1.52.1+ds-1build1 |
| HarfBuzz / FreeType / Fontconfig | 8.3.0-2build2 / 2.13.2+dfsg-1ubuntu0.2 / 2.15.0-1.1ubuntu2 |
| FriBidi / GLib | 1.0.13-3build1 / 2.80.0-6ubuntu3.10 |
| font packages | DejaVu 2.37-8, Noto CJK 1:20230817+repack1-3, Noto Color Emoji 2.047-0ubuntu0.24.04.1 |
| Vulkan | lavapipe llvmpipe (LLVM 20.1.2, 256 bits), adapter ID 5892941257450743403, process-local pinned VVL 1.3.290 |
| surface | 독립 Xvfb 640×480×24, 실제 XCB BGRA8 SwapChain; 물리 native desktop이 아님 |

새 검증 이미지만 공식 Ubuntu 패키지를 설치했고 호스트에는 설치하지 않았다. 실제 실행은 `--network none`, read-only UI/SDK/source bind, 신규 output mount, 지정 lvp ICD와 검증 layer로 실행했다. 실제 글꼴 SHA-256, package version 및 copyright, Dockerfile/build logs, 검증 layer identity는 [원자료 manifest](../benchmarks/results/phase11/2026-11-29/linux-glyph-provider-01/manifest.json)를 참조한다.

## 독립 픽셀 검증

테스트는 제품의 atlas packing과 PangoRenderer callback을 재사용하지 않는다. 별도 PangoFT2 context/layout의 `PangoLayoutIter` 위치와 native `pango_ft2_render_transformed`를 전체 크기 참조에 직접 래스터화한다. 겹치지 않는 영역은 native whole-layout mask와 대조하고 겹치는 glyph마다 명시적으로 source-over를 계산한다. 모든 pixel-center의 half-open DrawText clip과 색/alpha를 대조한다. 12프레임 × 320×96 전 영역, 라틴 ligature, 결합 부호, CJK 대체 글꼴, Arabic RTL 혼합 문장, 명시 줄바꿈, 분수 DPI, 반투명·clip, missing glyph, cache 이동/reset/오류 검사를 포함한다.

초기 실행 원자료와 두 분리 진단을 보존했다.

1. 첫 실행 (6/7): 결합 부호의 (12,3)은 Text bounds 밖인데 reference가 coverage를 포함했다. 제품 변경 없이 oracle의 모든 clip을 실제 half-open 계약에 맞췄다.
2. 두 번째 (6/7): Noto Sans CJK JP glyph 58199, nominal ink (1,-19 20×21), 실제 coverage는 top -20까지 존재해 픽셀 (74,11)의 alpha 9가 잘렸다. 독립 full-mask probe에서 guard로 해당 coverage를 확인하고 제품 raster crop을 수정했다.
3. 세 번째 (6/7): RTL glyph 겹침 (142,23)은 Pango aggregate mask 255였으나 실제 개별 coverage 236·56에 대한 GPU source-over는 240이다. aggregate mask와 다른 픽셀은 겹침에 국한됐으며 비겹침 차이는 0이었다. 기존 채널 허용 오차 ≤1을 바꾸지 않고 독립 CPU per-glyph source-over로 계약을 대조했다.
4. 최종 (7/7): 전 368,640픽셀 exact, 최대 채널 차 0. Native image/surface/validation 계약도 통과했다.

| 실제 실행 | 결과 |
|---|---|
| 고정 SDK Linux software | CTest 7/7; glyph 706,579 checks, 368,640/368,640 exact; fallback 2 faces, RTL 1 run, overlap 42 px (native aggregate와 6개 차이), missing/color rejection/cache/reset/validation PASS |
| 고정 SDK Linux external image | 1,132 checks, 704 exact pixels (blend 256), max delta 0, zero-copy/lifetime/validation PASS |
| 고정 SDK Linux external XCB surface | 34,606 checks, 34,560/34,560 exact BGRA8 pixels, max delta 0, 8 host Presents, 1 host resize, zero-copy/lifetime/validation PASS |
| 최신 SDK Linux source consumer | 5/5, 동일 glyph·image·surface oracle, 최신 fingerprint |
| 최신 SDK Linux installed consumer | 5/5, 동일 glyph·image·surface oracle, 최신 fingerprint |
| 외부 consumer negative configure/Core-only configure | 11/11 및 Core-only configure 성공 |
| Linux 설치 Core | 독립 consumer 1/1, ldd에서 Pango/Fontconfig/FreeType/HarfBuzz/SDK 의존성 없음 |
| 기존 Linux image (Pango 개발 패키지 없음), 기본 OFF | 6/6; glyph 미지원 유지, external image 640 및 surface 34,560 exact |
| Linux negative configure | 2/2: PangoFT2 없음 및 adapter OFF 시 ON 차단 |
| Windows Release | 최초 105/107(하위 CMake 두 테스트가 compiler 미탐색), MSVC 개발 셸로 두 테스트 각각 재검증 2/2 |
| Linux ASan/LSan | 최초 0/3: Fontconfig FcInit 320-byte leak 보고; 독립 Pango probe로 재현 후 explicit process shutdown 구성 3/3 |

안정 SDK fingerprint `f087dfc25690055367ae4df0fbb8d3b9533b348522ce3450e5d20997d0416f5d`, 최신 SDK fingerprint `8c31153515136da38fc23ea9335fd49d20b3d9bb642c0863be74961e4df292f3`. 기능·정확성 검증이며 성능 향상 수치로 해석하지 않는다.

## 메모리 수명 및 호스트 회귀

Windows에서 최초 107개 CTest 중 105개는 성공했다. 나머지 SDK pin rejection 및 external consumer 두 테스트는 하위 configure의 C++ compiler discovery 단계에서 실패했으므로 MSVC 개발 셸을 적용하여 두 테스트만 별도 재실행했고 2/2 성공했다. 107개 전부를 같은 실행에서 통과했다고 표기하지 않는다. 해당 최초/후속 logs를 모두 보존했다.

Linux에서 동일 Release에 `-fsanitize=address -fno-omit-frame-pointer`와 ASan linker flags만 추가했다. 첫 3개 fixture는 각각 동일한 LSan 320바이트(직접 256, 간접 64; 총 3 allocations)를 보고했다. stack은 PangoFT2의 GLib worker에서 시작한 Fontconfig `FcInit`과 Expat 설정 파싱 경로다. GraphicsUI, SDK, GPU를 전혀 사용하지 않는 독립 PangoFT2 프로그램에서도 정확히 320바이트가 재현됐고, 모든 local Pango 객체를 해제한 뒤 독립 프로세스에서만 `FcFini()`를 호출한 대조는 exit 0이었다. GraphicsUI는 공유 host의 전역 Fontconfig 상태를 종료하지 않는다.

별도 sanitizer 실행에서 오직 세 독립 테스트 실행 파일에 process-local 종료 shim을 preload했다. 자동 객체가 해제된 후 LSan 검사 전에 `FcFini()`를 호출하며 LeakSanitizer 비활성화·suppression·허용 기준 변경은 하지 않았다. 최종 3/3 및 glyph 368,640/image 704/surface 34,560 exact, validation 정상. 이는 explicit shutdown이 적용된 fixture 증거이며 원래 프로세스 구성의 0/3은 별도로 유지한다. 원래 ASan logs, Pango-only probe, 종료 shim의 소스와 실행 script, 새 ASan logs를 모두 보존했다.

## 재현

Linux development packages, Vulkan-Headers, lvp ICD, 실제 Khronos validation 및 XCB development headers가 준비된 환경에서:

```sh
cmake -S . -B out/linux-glyphs -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON \
  -DGUI_ENABLE_LINUX_GLYPHS=ON -DGFX_ENABLE_VULKAN=ON \
  -DGFX_VULKAN_HEADERS=/path/to/Vulkan-Headers -DGFX_VULKAN_XCB=ON \
  -DGUI_TEST_VULKAN_SOFTWARE=ON
cmake --build out/linux-glyphs --target gui_sdk_linux_glyph_tests \
  gui_sdk_adapter_tests gui_sdk_external_image_tests gui_sdk_external_surface_tests
ctest --test-dir out/linux-glyphs -V -R '^sdk_(vulkan_shader_(identity|profile)|adapter_(mock_contracts|vulkan_software.*))$'
```

독립 SDK 소스/설치 연결 재현은 `tests/test_external_sdk_target.py`의 `--linux-glyphs --vulkan-software --images --surface --vulkan-headers /path/to/Vulkan-Headers` 옵션을 사용한다. 세부 argument와 실행 환경은 보존된 shell script를 참조한다.

## 남은 수용 조건

P11-05의 Windows 물리 Vulkan과 Linux 격리 software+XCB, 선택형 Linux grayscale glyph 경로를 검증했다. 원래 Linux 물리 GPU/native 화면 수용 조건은 이 Docker 환경의 `/dev/dri`·`/dev/dxg` 미노출로 미실행이다. P11-05는 차단 상태로 유지한다. Linux color glyph 및 portable editor/IME/caret/selection은 P13-06에 연결하되 grayscale 결과로 대체하지 않는다. 기존 장기 native resize/physical churn(P9-06)과 CI 결제 차단(P19-04)도 별도 상태다.
