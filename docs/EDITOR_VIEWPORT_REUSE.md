# P9-06 Viewport 작업 집합 재사용과 GBV 표면 경계

2026-11-26. [기존 P9-06 결과](EDITOR_INTEGRATION.md)는 보존한다. 이 작업은 GraphicsUI의 반복 Viewport 할당을 줄이기 위한 제품 구현과 **고정 표면 독립 진단**이다. 원래 리사이즈·부동/재도킹의 물리 GPU 수용을 대체하지 않는다.

## 원인과 범위

GraphicsSDK의 [전체 GBV 재사용 조사](https://github.com/blackvrice/GraphicsSDK/blob/95967d2ea3c2412fa1b51ee21a2e8fcee0759a59/docs/PHASE2_GBV_RECLAMATION_REPORT.md)는 SDK를 사용하지 않고 native committed/placed texture 생성·해제를 할 때도 GBV state-tracking 경로와 메모리 증가가 연결됨을 보였고, 고정 자원 profile의 300초 판정은 통과했다. 이 작업은 SDK를 수정하거나 고정 pin을 변경하지 않는다.

현재 GTX 1660 SUPER(621.01), 고정 SDK `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`의 `createSwapChain`/`resize`만 사용하는 별도 프로세스에서 숨긴 HWND 하나와 3개의 고정 extent(512×384, 576×424, 328×190)를 400회 전환했다. 각 샘플의 SDK 자원은 2개, 미완료 제출은 0이다. 렌더링, shader, video decoding은 하지 않는다.

| 조건 | 40회 PrivateUsage | 400회 PrivateUsage | 증가 |
|---|---:|---:|---:|
| validation-on | 206.79 MiB | 368.78 MiB | 161.99 MiB |
| validation-off 대조 | 83.14 MiB | 83.14 MiB | 0.00 MiB |

validation-on 오류 카운트는 0이었다. 동일 HWND를 유지해도 표면 실제 resize는 새 backbuffer 할당을 요구한다. 이 관측은 특정 드라이버 내부 원인을 확정하지 않으며, 원래 P9-06의 full-churn 검증이나 GraphicsSDK P2-ACC-01을 완료 처리하지 않는다.

## 구현

`Options::reuse_viewport_textures`를 opt-in으로 추가하고 두 편집기의 정상 GPU 진입점에서 활성화했다. 렌더러 1개당 크기·format·renderTarget/depthStencil을 구분한다. 삭제되지 않은 공개 불변 이미지의 텍스처는 덮어쓰지 않는다. 같은 단일 GPU queue의 순서에 의해 이전 제출의 읽기와 다음 덮어쓰기 사이 수명을 보장한다. 명목 texel 64MiB 및 12개로 제한하고, idle slot만 최근 사용순으로 퇴출한다. 예산 초과 요청은 일반 uncached texture로 성공/실패 계약을 유지한다. 복구 성공은 이전 세대 cache를 전부 제거한다. generic offscreen·UI atlas·swapchain에는 이 cache를 적용하지 않는다.

추가 SDK 회귀는 두 프레임 이상 역순 회수와 원본 alias 보존, 반복 업로드·3D/D32·일반 geometry 출력, 15개 동시 보유와 12개 cap, 5개의 2048² RGBA8 출력과 64MiB cap, device recovery 뒤 stale viewport 거부를 검사한다. WARP에서는 recovery까지, GTX full validation에서는 pixel과 budget을 검증한다.

## 고정 표면 장시간 진단

기존 편집기의 입력·모델·두 프레임 역순 회수·효과·카메라·pixel·유휴와 종료 조건을 유지한다. 실제 resize/부동·재도킹만 별도 진단에서 제외하고, 저장 Dock 레이아웃 복원 전후의 HWND/부모/client extent가 동일하며 기존 frame ticket이 계속 유효한지 확인한다. 첫 진단은 Dock 레이아웃 복구를 생략하여 warmup에서 실패했고, 레이아웃 복구 및 ticket 검증을 추가했다. 실패 기록을 보존한다.

```powershell
python tools/run_editor_soak.py --build-dir out/editor-integration --output out/fixed-surface-control --adapter hardware --fixed-surface-diagnostic
```

완료 보고서는 `surface_churn: false`, `status: diagnostic_passed`로 봉인되며 일반 판정기는 이 receipt를 full-churn 결과로 받아들이지 않는다. duration·warmup·PrivateUsage·idle·자원 수명·validation 기준 자체는 기존과 동일하다. 원래 P9-06은 `--fixed-surface-diagnostic` 없이 실행하며 별도 검증이다.

### GTX validation-on 고정 표면 결과

| 앱 | 활성 / 유휴(초) | 반복 | 대조 픽셀 | PrivateUsage peak/tail/final 증가(MiB) | 유휴 CPU / Present |
|---|---:|---:|---:|---:|---:|
| Media | 300.093 / 20.0119 | 1,142 | 452,614,570 | 1.56 / -13.05 / -14.03 | 0% / 0 |
| Game | 300.007 / 20.0106 | 1,143 | 336,261,456 | 3.42 / -0.90 / -0.07 | 0% / 0 |

총 2,285회·788,876,026픽셀을 대조했다. Media는 settled native 3개/1,376,256바이트, Game은 7개/8,585,216바이트를 유지했다. 장치 세대·핸들·미완료 제출 검사와 종료가 모두 통과했고, 두 실행은 독립 분석기에서도 `diagnostic_passed`다. 이 결과는 원래 surface-churn 수용과 구분한다.

### 원래 물리 GPU surface-churn 재검증

동일 최종 실행 파일로 일반 프로필을 두 앱 각각 300초 활성/20초 유휴로 시작했다. 종료 전 peak 제한 64MiB를 그대로 적용했다. 두 실행이 독립적으로 중단됐다.

| 앱 | 관측 활성 시간 | 반복 | PrivateUsage 증가 | native 자원 | 결과 |
|---|---:|---:|---:|---:|---|
| Media | 15.5505초 | 56 | +91.17 MiB | 3 → 3 | peak 초과 중단 |
| Game | 15.3315초 | 59 | +96.80 MiB | 11 → 11 | peak 초과 중단 |

체크포인트의 미완료 제출 및 OS 핸들 조건은 유지됐다. 이 결과와 고정 표면 대조, 수정 전 독립 resize probe는 반복 Viewport 할당과 native surface resize 경로를 구분한다. 여기서 원래 물리 GPU 300초 수용은 실패이며 기준·validation·workload를 낮추지 않는다. 대체 adapter/runtime에서의 원래 수용은 별도 실제 결과가 필요하다.

### WARP 원래 surface-churn 최신 검증

| 앱 | 활성 / 유휴(초) | 반복 | 대조 픽셀 | PrivateUsage peak/tail/final 증가(MiB) | 유휴 CPU / Present |
|---|---:|---:|---:|---:|---:|
| Media | 60.1365 / 20.0120 | 224 | 80,577,280 | 3.23 / 2.51 / 1.43 | 0% / 0 |
| Game | 60.0229 / 20.0132 | 222 | 65,310,624 | 5.02 / 2.39 / 1.20 | 0% / 0 |

두 프로필은 `surface_churn: true`, `status: passed`. 기존 리사이즈·부동/재도킹과 이전 ticket 무효화, HWND 유지·핸들·자원·pixel·memory·idle·종료를 검증했다. 실제 물리 GPU의 실패와 대체하지 않는다.

[새 원자료 및 manifest](../benchmarks/results/phase9/2026-11-26/editor-viewport-reuse-01/manifest.json). 독립 resize probe는 이 경로의 `resize-probe/resize.cpp`를 고정 SDK Release library(`/MD`, C++23, D3D12/DXGI/D3DCompiler/PSAPI/User32)와 빌드 후 `resize.exe on`, `resize.exe off`를 별도 프로세스로 실행한다. 기존 전체 프로필의 원자료는 [이전 manifest](../benchmarks/results/phase9/2026-11-26/editor-integration-01/manifest.json)에 있다.

## 회귀와 판정

- Release 전체 CTest **109/109**(111.92초), 집중 7/7, 설치 Core 독립 Media 2/2·Game 4/4.
- WARP reuse 전용 회귀 347,136픽셀(복구 포함), GTX validation-on reuse 회귀 344,064픽셀 및 14 native resources cap 통과. 대형 출력으로 64MiB 명목 제한도 검사했다.
- 기본 ASan RelWithDebInfo 기능·수명 대상 14/14. 장시간 smoke의 프로세스 메모리 기준은 기본 ASan 설정에서 이번에 다시 실행하지 않았다. 별도의 `ASAN_OPTIONS=quarantine_size_mb=16:thread_local_quarantine_size_kb=64` 제어 진단 smoke 2/2 통과. 작은 quarantine은 use-after-free 탐지 민감도를 줄일 수 있다. Release 메모리 수용은 원래 기준으로 별도 기록했다.

제품 Viewport 캐시의 기능·수명과 해당 고정 표면 진단은 완료했다. **P9-06 상태는 진행중**이며 실제 surface-churn 물리 GPU 검증이 남는다.

### 후속: Intel UHD 770 대체 adapter 검증

2026-11-26. 같은 고정 SDK에서 exact Intel(R) UHD Graphics 770을 선택하고 동일 숨긴 HWND, 동일 3 extent, 400회 resize를 독립 실행했다. 40→400회의 PrivateUsage는 validation-on **+634.55 MiB**, validation-off **+487.19 MiB**. 둘 다 SDK 자원 2개·미완료 제출 0을 유지했다. 이 장치에서는 validation-off도 증가했으므로 현상을 GBV만으로 일반화하지 않는다. 대체 GPU 역시 현재 원래 P9-06 수용에는 적합하지 않다. [원자료](../benchmarks/results/phase10/2026-11-26/product-baseline-01/intel-resize-control/provenance.json).
