# GraphicsUI 19종 공식 공개 API 예제 스위트 (`P26-02`)

모든 예제는 내부 구현 헤더나 OS/GPU 헤더 없이 **오직 공개 API(`GraphicsUI::Core` 및 `graphics_ui_c.h`)** 만으로 빌드·실행된다.

## 독립 프로젝트 빌드 방법 (`find_package`)

```sh
cmake -S examples/official-suite -B out/official-suite-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=out/p26-01-sdk-install
cmake --build out/official-suite-build
ctest --test-dir out/official-suite-build --output-on-failure
```

## 19종 예제 목록

| # | 파일 | 검증 영역 |
|---|---|---|
| 01 | `01_hello_world.cpp` | `ComponentTree` + `Layout` + `DisplayList` + `MockRenderer` |
| 02 | `02_control_gallery.cpp` | `ControlTemplateRegistry` + 16종 확장 컨트롤 (`NumericUpDown`, `RangeSlider`, `ComboBox`, `Wizard` 등) |
| 03 | `03_theme_gallery.cpp` | `ThemeManager` + 50종 공식 테마 전환 + WCAG 대비 감사 |
| 04 | `04_material_effect_gallery.cpp` | Acrylic/Mica/Frosted/Aero/Glossy 소재 및 `EffectQuality` 자동 폴백 |
| 05 | `05_theme_designer_demo.cpp` | `ThemeDesignerSession` 복제·편집·Undo/Redo·양방향 GCSS 동기화·AOT 내보내기 |
| 06 | `06_dialog_gallery.cpp` | `UnifiedDialogService` (Native/Custom/Auto, Capability, 테마 상속, `CustomFileBrowserModel`) |
| 07 | `07_multi_window.cpp` | `ApplicationHost` + 창별 테마 오버라이드 + 멀티 모니터 DPI |
| 08 | `08_docking.cpp` | `DockLayout` 교차 창 드래그·분리/재도킹·Auto-Hide·v1 저장/복원 |
| 09 | `09_datagrid.cpp` | `TableEditorModel` 100,000행 가상화·희소 편집·Undo/Redo·CSV |
| 10 | `10_code_editor.cpp` | `CodeEditorModel` + `CodeEditorMinimapModel` + `CompletionPopupModel` |
| 11 | `11_gxml_app.cpp` | GXML/GCSS 확장 파싱(`g:if`/`g:for`/`theme:*`) + 바이너리 AOT(`GUIA` v1) |
| 12 | `12_cpp_app.cpp` | 순수 C++23 `StateStore` + `ComponentTree` 카운터·상태 앱 |
| 13 | `13_hybrid_app.cpp` | `GxmlBindingEngine`(Two-Way/ValueConverter/Validation) + `GxmlHotReloadController` |
| 14 | `14_designer_app.cpp` | `DesignerEngine` GXML 노드 스팬 파싱·트랜잭션 패치 |
| 15 | `15_game_runtime_ui.cpp` | `GameRuntimeHost` HUD 프레임 예산·뷰포트·월드 UI 앵커 |
| 16 | `16_image_viewer.cpp` | `ImageViewerModel` 고정점 줌·팬·90° 회전·픽셀 역변환 |
| 17 | `17_data_visualization.cpp` | `PlotViewModel`(100k 포인트 다운샘플링) + `GraphViewModel`(Force Layout/BFS) |
| 18 | `18_industrial_dashboard.cpp` | `industrial_control` 테마 + 텔레메트리 플롯 + 알람 테이블 + `PlatformIntegrationService` |
| 19 | `19_c_abi_theme_pack.cpp` | `graphics_ui_c.h` C11 C ABI + 선택 테마 `.guit` AOT 번들 라운드트립 |
