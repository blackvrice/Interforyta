# P35-06: 최종 외부 제품 통합 검증 보고서

- **작업 ID**: `P35-06`
- **검증 일자**: `2026-12-08`
- **검증 스위트**: `tests/test_p35_external_product_integration.py` (`4/4 OK`, `22.288s`)
- **대상 설치 SDK**: `out/p19-10-install` (`GraphicsUI 1.0.0`, `find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)`)
- **원시 영수증**: `benchmarks/results/phase35/2026-12-08/p35-06-external-product-integration/receipt.json`

## 1. 8종 대표 애플리케이션 카테고리 독립 SDK 통합 결과

| 카테고리 | 검증 소비자 앱 | 빌드/실행 환경 | 결과 |
| --- | --- | --- | --- |
| **Desktop** | `02_control_gallery`, `03_theme_gallery`, `06_dialog_gallery`, `07_multi_window`, `12_cpp_app` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **GXML** | `11_gxml_app`, `13_hybrid_app` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **C ABI** | `examples/c11-consumer` (`/std:c11 /W4 /WX`), `19_c_abi_theme_pack` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS (`C11_GUI_CONSUMER_PASS`, `4.976s`) |
| **IDE** | `08_docking`, `10_code_editor`, `14_designer_app` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **Game** | `15_game_runtime_ui` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **Industrial** | `18_industrial_dashboard` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **Data** | `09_datagrid`, `16_image_viewer`, `17_data_visualization` | 클린 임시 빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS |
| **Sandbox 외부 소비** | `external_sandbox_host_consumer` (`/W4 /WX`, 완전 외부 임시 프로젝트) | 클린 임시 소스+빌드 디렉터리 + 설치 `GraphicsUI 1.0.0` | PASS (`EXTERNAL_SANDBOX_HOST_CONSUMER_PASS`, `6.329s`) |

- **Interactive Suite 20종 전체 (`test_02`)**: `20/20 Passed` (`10.821s`)
- **공개 API 경계 및 정적 헤더 감사 (`test_01`)**:
  - `tools/audit_public_api.py --check`: `version=1.0.0, headers=67, symbols=655, violations=0`
  - 23개 외부 소비자 소스 파일 전수 검사: 내부(`src/`), OS(`windows.h`/`X11/`/`AppKit/`), GPU(`d3d12.h`/`vulkan/`), `graphics-ui/sdk/`, `graphics-ui/platform/` 직접 include **0건**

## 2. 외부 Sandbox 호스트 소비자 검증 범위 및 투명성 기록

- 로컬 머신에 별도 `D:\source\Sandbox` 저장소는 존재하지 않으므로(`local_external_sandbox_repo_present: false`), `AGENTS.md` §1(외부 저장소 비수정·읽기 전용 경계)을 준수하며 GraphicsUI 저장소 외부의 완전 클린 임시 디렉터리에 독립 CMake 소비자(`ExternalSandboxHostConsumer`)를 생성하여 검증했다.
- `ExternalSandboxHostConsumer`는 GraphicsUI 소스 트리 경로를 전혀 참조하지 않고 설치된 `GraphicsUI::Core` 공개 API만으로 `ThemeManager`(`game_editor.dark`), `RenderPolicyController`(`hybrid` 애니메이션→유휴 전환), `DockLayout`(4패널 분할·직렬화 복원), `PropertyGridModel`(엔티티 속성 트랜잭션), `GameRuntimeHost`(HUD 마운트·레이아웃 해석), `parseGxmlGcssRuntime`(선언형 UI 마운트), `IdeWorkspaceShell`을 `/W4 /WX` 경고 0건으로 빌드·실행 통과했다.

## 3. 재현 명령

```powershell
py -m unittest tests/test_p35_external_product_integration.py -v
```
