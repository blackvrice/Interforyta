# P19-12 Windows 사전 릴리스 게이트 종합 체크리스트

- **기록 시각(UTC):** `2026-12-02T03:02:36.996018+00:00`
- **Git HEAD:** `203135a9413cc4344bb5f997acf85a05102b6fa5`
- **Windows 게이트 통과:** `12/12` (`PASS`)
- **명시적 릴리스 판정:** `windows_preview_ready_only__3os_ga_blocked_by_external_gates`
- **검증된 배포 아티팩트:** `GraphicsUI-0.0.1-win64.zip` (`6,223,395` bytes, SHA-256 `95ff161994f4c558fd32ea2bdb8f997477fac7aae3904148df2176999f15603f`)

## 1. Windows 자동 게이트 실행 결과

| 게이트 | 결과 | 소요 시간 (ms) |
|---|---:|---:|
| `roadmap_registry_check` | **PASS** | 88.32 |
| `roadmap_unit_tests` | **PASS** | 117.34 |
| `public_api_boundary_audit` | **PASS** | 116.06 |
| `public_api_unit_tests` | **PASS** | 226.80 |
| `offline_docs_link_audit` | **PASS** | 89.32 |
| `docs_and_clean_tutorial_tests` | **PASS** | 4599.19 |
| `gxml_incremental_aot_unit` | **PASS** | 429.61 |
| `bundle_manifest_unit` | **PASS** | 138.82 |
| `core_layout_abi_large_doc_ctests` | **PASS** | 250.63 |
| `gxml_ctests` | **PASS** | 4256.98 |
| `sdk_d3d12_3apps_warp_ctests` | **PASS** | 4177.91 |
| `portable_bundle_9checks_clean` | **PASS** | 11818.00 |

## 2. 미충족 크로스 플랫폼 / 외부 차단 게이트 (3 OS GA 보류 사유)

| ID | 상태 | 제목 | 차단/환경 조건 |
|---|---|---|---|
| `P11-05` | `blocked` | Vulkan 제품 렌더러 | Linux 실제 물리 Vulkan GPU/native desktop 수용 검증: 현재 isolated Docker 환경의 /dev/dri·/dev/dxg 미노출. Linux grayscale native provider/software oracle은 완료했지만 물리 화면·GPU 결과를 대체하지 않는다. Linux 색 글꼴·portable caret/cluster/IME 편집은 P13-06 범위. |
| `P11-06` | `planned` | Metal 제품 렌더러 | macOS Metal 실제 물리 장치 필요 (가용성 확인 후 실제 실행). |
| `P11-09` | `blocked` | 실제 surface churn 메모리 원인/수용 | 원래 physical full-churn 증거 미충족. GTX validation-on 및 Intel UHD 770 독립 resize 메모리 증가; GraphicsSDK/driver 분리 조사 및 실제 장치 gate 필요. |
| `P11-11` | `blocked` | 공통 Application Host 기반 | Linux X11 inline/XIM spot/supportable feedback 및 Settings 시각 표시 완료. P11-18 순수 no-string XIM wire는 libX11 transport 제약, macOS AppKit integration은 실행 환경 미가용. 실제 시스템 언어 IME/candidate UI·Wayland·physical Linux는 별도 수용. |
| `P11-18` | `blocked` | Linux XIM 순수 feedback-only wire 수용 | 현재 Ubuntu libX11 1.8.7의 공개 XIM callback에서 no-string wire의 feedback array가 손실되어 deletion과 구별 불가. 공개 API가 정보를 전달하는 libX11/별도 backend 검증 환경 필요. 시스템 패치·비공개 Xlib transport 가로채기는 하지 않음. |
| `P19-04` | `blocked` | Windows/Linux/macOS CI matrix | GitHub 계정 결제/지출 한도 해결 및 실제 CI 재실행이 필요하다. 최종 패키지 선행 조건도 별도 충족해야 한다. |
| `P19-05` | `planned` | 물리 GPU·IME·접근성·다중창 실기 | 실제 3 OS/물리 GPU, 다중 모니터·IME·스크린리더·사용자 세션 필요; P7 실기 증거 재사용 시 실제 범위 검토. |
