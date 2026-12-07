# P35-05: GCSS/GXML 테마 3-Way 성능 비교 검증 보고서

- **작업 ID**: `P35-05`
- **측정 일자**: `2026-12-08`
- **환경**: Windows 11, MSVC 19.44 (`vcvars64`, C++23, Release), GraphicsSDK snapshot `681f0b33a5c4ae866ccc5bf7a89e77639ddccb5d`
- **대상 하드웨어/백엔드**:
  - 물리 GPU: NVIDIA GeForce GTX 1660 SUPER (D3D12 Native Present, 1920×1080, `validation=false`)
  - 소프트웨어 검증: Microsoft Basic Render Driver / WARP (D3D12 Native Present, 1920×1080, `validation=true`)
- **측정 바이너리**: `gui_sdk_p35_theme_3way_benchmark` (`tests/sdk_p35_theme_3way_benchmark.cpp`, CTest `sdk_p35_theme_3way_benchmark_warp`)
- **원시 JSON 증거**:
  - `benchmarks/results/phase35/2026-12-08/p35-05-theme-3way/hardware_gtx1660s.json`
  - `benchmarks/results/phase35/2026-12-08/p35-05-theme-3way/warp_validation.json`

## 1. 비교 대상 (3-Way)

1. **C++ Built-in Theme**: `registerAllOfficialThemes` 기반 내장 `fluent2.dark` 프리셋
2. **GCSS Runtime Disk**: `resources/themes/fluent2-dark/` (`theme.json` + `tokens.gcss` + `controls.gcss`) 디스크 파싱 및 런타임 등록
3. **GCSS/GXML Binary AOT (`.guit` v2)**: `BinaryThemePack::compileThemeSpec`로 컴파일된 `.guit` 바이너리 역직렬화 및 등록

## 2. 실측 결과 요약 (물리 GPU: GTX 1660 SUPER, 1080p)

| 측정 항목 | C++ Built-in (P50 / P95 / P99) | GCSS Runtime (P50 / P95 / P99) | `.guit` AOT (P50 / P95 / P99) | 비고 |
| --- | ---: | ---: | ---: | --- |
| **테마 로드/파싱 (ms)** | `0.0001` / `0.0001` / `0.0002` | `0.3712` / `0.4179` / `0.7030` | `0.0007` / `0.0007` / `0.0109` | AOT가 GCSS 대비 **약 530× 고속** |
| **테마 전환 (ms)** | `0.0001` / `0.0001` / `0.0001` | `0.0001` / `0.0001` / `0.0001` | `0.0000` / `0.0001` / `0.0001` | 3-Way 모두 1µs 이하 |
| **CPU 프레임 빌드 (100 컨트롤, ms)** | `0.1337` / `0.1449` / `0.1462` | `0.1242` / `0.1397` / `0.1916` | `0.1254` / `0.1661` / `0.1855` | 회귀 없음 (동등 수준) |
| **1080p Native Present Wall (ms)** | `3.6084` / `3.9128` / `4.9877` | `3.6078` / `3.7221` / `3.7377` | `3.2657` / `3.7470` / `3.8231` | AOT가 C++ 대비 회귀 없음 (`0.905×`) |
| **1080p GPU Timestamp (ms)** | `0.7290` / `0.7324` / `0.7329` | `0.7287` / `0.7311` / `0.7332` | `0.5957` / `0.7326` / `0.7328` | GPU 커맨드/배칭 회귀 0% |

### 추가 지표 (GTX 1660 SUPER)
- **테마 패키지 크기**:
  - GCSS 텍스트 디렉터리 (`theme.json` + `tokens.gcss` + `controls.gcss`): **`4,609 B`**
  - Binary AOT (`.guit` v2): **`432 B`** (**90.6% 크기 절감**)
- **Hot Reload 지연 시간** (파일 수정 → 디스크 재파싱 → 테마 재등록 → `DisplayList` 반영):
  - P50: **`0.4247 ms`**, P95: **`0.5651 ms`**, P99: **`0.5651 ms`** (`10`회 측정)
- **프로세스 Private Memory**: `385.402 MiB` (Hardware D3D12 1080p Swapchain 포함)

## 3. WARP + D3D12 Validation 검증 결과 (`validation=true`)

- **어댑터**: Microsoft Basic Render Driver (WARP), D3D12 Debug Layer 활성화 (`validation=true`, 오류 0건)
- **테마 로드 P50**: C++ `0.0001 ms` / GCSS `0.3630 ms` / AOT `0.0007 ms`
- **CPU 프레임 빌드 P50 (100 컨트롤)**: C++ `0.1306 ms` / GCSS `0.1364 ms` / AOT `0.1274 ms`
- **1080p GPU Timestamp P50 (WARP)**: C++ `26.3249 ms` / GCSS `25.4073 ms` / AOT `25.7406 ms`
- **Hot Reload P50**: `0.4258 ms` (`P95=0.4338 ms`)
- **프로세스 Private Memory**: `135.652 MiB`
- **CTest**: `sdk_p35_theme_3way_benchmark_warp` — `1/1 Passed (1.15 sec)`

## 4. 재현 명령

```powershell
# 1. 빌드
cmd /c '"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build out/v0.1.0-sdk050-win --target gui_sdk_p35_theme_3way_benchmark'

# 2. 물리 GPU (GTX 1660 SUPER) 측정
out\v0.1.0-sdk050-win\gui_sdk_p35_theme_3way_benchmark.exe --json-out benchmarks/results/phase35/2026-12-08/p35-05-theme-3way/hardware_gtx1660s.json

# 3. WARP + D3D12 Validation 측정 및 CTest
out\v0.1.0-sdk050-win\gui_sdk_p35_theme_3way_benchmark.exe --warp --validation --json-out benchmarks/results/phase35/2026-12-08/p35-05-theme-3way/warp_validation.json
ctest --test-dir out/v0.1.0-sdk050-win -R sdk_p35_theme_3way_benchmark_warp --output-on-failure
```

## 5. 결론 및 한계

- `.guit` v2 Binary AOT 테마는 GCSS 텍스트 런타임 파싱 대비 **로드 속도 약 530× 향상**, **패키지 크기 90.6% 절감**을 달성하면서도, CPU 프레임 빌드 및 1080p Native Present / GPU Timestamp에서 순수 C++ 내장 테마 대비 성능 회귀가 없음을 물리 GPU(`GTX 1660 SUPER`)와 WARP `validation=true` 양쪽에서 입증했다.
- GCSS Runtime 경로 역시 Hot Reload P50 `0.425 ms` 수준으로 개발/디자인 반복 워크플로에 충분한 즉각 반응성을 확인했다.
- 본 측정은 Windows 11 D3D12(Hardware + WARP) 기준이며, Linux Vulkan / macOS Metal 실기 측정은 해당 OS 실기 환경 확보 시 별도 run 디렉터리로 분리 기록한다.
