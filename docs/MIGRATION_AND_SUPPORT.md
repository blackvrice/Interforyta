# GraphicsUI 지원 매트릭스, 마이그레이션 가이드 및 알려진 한계

- **기준 버전:** `0.0.1` (`CMakeLists.txt` 정본)
- **관련 문서:** [API_REFERENCE.md](API_REFERENCE.md) · [QUICKSTART_TUTORIAL.md](QUICKSTART_TUTORIAL.md) · [P19_API_ABI_SEMVER_POLICY.md](P19_API_ABI_SEMVER_POLICY.md) · [DEVELOPMENT_STATUS.md](DEVELOPMENT_STATUS.md)

---

## 1. 플랫폼 및 백엔드 지원 현황 (실측 기준)

| 계층 / 백엔드 | Windows 11 (x64, MSVC) | Linux (Ubuntu / X11) | macOS (Metal / AppKit) | 비고 |
|---|---|---|---|---|
| `GraphicsUI::Core` (C++23) | **검증 완료** (Release + 설치 소비자) | **검증 완료** (GCC O2/O3 + ASan/UBSan/LSan) | 미검증 (장비 미가용) | OS/GPU 비의존 |
| `GraphicsUI::SdkRenderer` D3D12 | **검증 완료** (WARP validation-on + 물리 GPU) | 해당 없음 | 해당 없음 | 3종 신규 앱 실측 완료 |
| `GraphicsUI::SdkRenderer` Vulkan | **부분 검증** (물리 GTX) | **소프트웨어 검증** (lavapipe/Xvfb) | 해당 없음 | 물리 Linux GPU는 `P11-05` 차단 |
| `GraphicsUI::SdkRenderer` Metal | 해당 없음 | 해당 없음 | **미구현** (`P11-06` 대기) | macOS 실기 필요 |
| GXML 0.2 AOT (`tools/gxmlc.py`) | **검증 완료** (`--compile-ir`, `--serve-jsonl`) | **검증 완료** | 미검증 | Python 3.10+ |
| 포터블 배포 번들 (`package_windows_bundle.py`) | **검증 완료** (클린 격리 9/9 PASS) | 미구현 | 미구현 | [P19-09](P19_WINDOWS_PORTABLE_BUNDLE.md) |

---

## 2. 마이그레이션 가이드

### 2.1 GXML 0.1 → GXML 0.2 / GCSS

1. **모델 파일(`*.model.json`) 스키마:** 최상위에 `"format": 1`과 `"fields"` / `"commands"` 객체를 명시해야 합니다([start_screen.model.json](../examples/ide/screens/start_screen.model.json) 참조).
2. **GCSS 색상 속성:** 배경색은 `background` 대신 `background-color`를 사용합니다.
3. **AOT 컴파일 명령:** 기존 레거시 네이티브 코드젠 대신 `--compile-ir` / `--compile-core` / `--compile-hybrid-header` + `--source-map` + `--cache-dir`를 사용합니다.
4. **Hot Reload 워크플로:** 편집기/디자이너 저장마다 프로세스를 새로 띄우는 대신 `py tools/gxmlc.py --serve-jsonl` 상주 워커를 사용하면 지연시간을 5.59x~38.74x 단축할 수 있습니다.

### 2.2 `LayoutCache::measure` → `LayoutCache::measureIncremental`

- 대형 컴포넌트 트리(500~10,000+ 노드)에서 일부 리프/패널만 수정되는 편집 워크로드는 `LayoutCache::measureIncremental(tree, nodes, viewport, dirty_components, &stats)`를 권장합니다([P18-13 보고서](P18_CORE_INCREMENTAL_LAYOUT_CACHE.md)).
- `tree.revision` 변경, `viewport` 리사이즈, `flex` 컨테이너 또는 `style.kind` 변경 시 자동으로 전체 `measureLayout()`으로 폴백하므로 호출자가 별도로 무효화를 관리하지 않아도 오라클 일치가 보장됩니다.

### 2.3 `SdkRenderer` Win32 SwapChain 연결 계약

- `sdk::Renderer::create(opts)` 호출 시 `opts.surface = sdk::SurfaceKind::offscreen`으로 렌더러를 생성한 뒤, `renderer->attachSurface(sdk::Win32Surface{hwnd, width, height})`로 DXGI SwapChain을 연결해야 합니다.

---

## 3. Deprecation 및 알려진 한계 / 차단 사항

- **Deprecation 정책:** `1.0.0` 이후 파괴적 변경은 최소 1개 MINOR 릴리스의 `[[deprecated("...")]]` 예고가 필수입니다([P19_API_ABI_SEMVER_POLICY.md](P19_API_ABI_SEMVER_POLICY.md)).
- **알려진 차단 사항 (정직한 미수용 보존):**
  - `P11-05`: Linux 물리 Vulkan GPU / 네이티브 데스크톱 수용은 현재 Docker 환경의 `/dev/dri` 미노출로 차단.
  - `P11-06`: macOS Metal 제품 렌더러 및 AppKit 통합은 macOS 실기 미가용으로 대기.
  - `P11-09`: 물리 GPU 반복 swapchain resize(surface churn) 메모리 증가 원인 조사 및 300+20초 게이트 미충족.
  - `P11-18`: Ubuntu `libX11 1.8.7` 공개 XIM 콜백의 순수 no-string feedback-only wire 손실 제약.
  - `P19-04`: GitHub Actions 3 OS CI matrix는 계정 결제/지출 한도 해제 후 재실행 필요.
