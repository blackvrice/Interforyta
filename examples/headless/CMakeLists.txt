cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(GraphicsUIHeadlessExamples LANGUAGES CXX)
  include(CTest)
  find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)
  if(TARGET GraphicsSDK::Core OR TARGET GraphicsUI::Research)
    message(FATAL_ERROR "The installed example project requires only GraphicsUI::Core")
  endif()
endif()

foreach(example IN ITEMS hello_world settings)
  set(target gui_core_${example})
  add_executable(${target} ${example}.cpp)
  target_link_libraries(${target} PRIVATE GraphicsUI::Core)
  if(MSVC AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    target_compile_options(${target} PRIVATE /utf-8)
  endif()
  if(BUILD_TESTING)
    add_test(NAME core_${example}_snapshot_contracts COMMAND "${CMAKE_COMMAND}"
      "-DPROGRAM=$<TARGET_FILE:${target}>"
      "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/snapshots/${example}.txt"
      "-DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/${example}-$<CONFIG>.actual.txt"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/compare_snapshot.cmake")
  endif()
endforeach()

add_subdirectory(learning)

add_executable(gui_core_virtual_list virtual_list.cpp)
target_link_libraries(gui_core_virtual_list PRIVATE GraphicsUI::Core)
add_executable(gui_core_data_views data_views.cpp)
target_link_libraries(gui_core_data_views PRIVATE GraphicsUI::Core)
add_executable(gui_core_visual_effects visual_effects.cpp)
target_link_libraries(gui_core_visual_effects PRIVATE GraphicsUI::Core)
add_executable(gui_core_inspector inspector.cpp)
target_link_libraries(gui_core_inspector PRIVATE GraphicsUI::Core)
if(MSVC AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  target_compile_options(gui_core_inspector PRIVATE /utf-8)
endif()

set(repository "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(common_fixtures "${repository}/fixtures")
set(fixture_tools "${repository}/tools")
if(EXISTS "${fixture_tools}/fixture_codegen.py" AND EXISTS "${common_fixtures}/m1-dashboard.json")
  find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
  set(screen_assets "${CMAKE_CURRENT_BINARY_DIR}/screen-assets")
  set(screen_headers "${screen_assets}/settings_fixture.hpp" "${screen_assets}/screen_tokens.hpp"
    "${screen_assets}/dashboard_fixture.hpp" "${screen_assets}/editor_fixture.hpp" "${screen_assets}/m1_fixture.hpp")
  add_custom_command(OUTPUT ${screen_headers}
    COMMAND "${Python3_EXECUTABLE}" "${fixture_tools}/fixture_codegen.py" --fixtures "${common_fixtures}"
      --core --output "${screen_assets}/settings_fixture.hpp" --core-tokens "${screen_assets}/screen_tokens.hpp"
    COMMAND "${Python3_EXECUTABLE}" "${fixture_tools}/dashboard_assets.py" --fixtures "${common_fixtures}" --output "${screen_assets}/dashboard_fixture.hpp"
    COMMAND "${Python3_EXECUTABLE}" "${fixture_tools}/editor_assets.py" --fixtures "${common_fixtures}" --output "${screen_assets}/editor_fixture.hpp"
    COMMAND "${Python3_EXECUTABLE}" "${fixture_tools}/m1_assets.py" --fixtures "${common_fixtures}" --output "${screen_assets}/m1_fixture.hpp"
    DEPENDS "${fixture_tools}/fixture_codegen.py" "${fixture_tools}/dashboard_assets.py" "${fixture_tools}/editor_assets.py"
      "${fixture_tools}/m1_assets.py" "${common_fixtures}/settings.json" "${common_fixtures}/dashboard.json"
      "${common_fixtures}/editor.json" "${common_fixtures}/m1-dashboard.json" "${common_fixtures}/tokens.json"
    VERBATIM)
  add_library(GraphicsUIExampleScreens STATIC dashboard.cpp editor.cpp settings_fixture.cpp ${screen_headers})
  target_include_directories(GraphicsUIExampleScreens PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" PRIVATE "${screen_assets}")
  target_link_libraries(GraphicsUIExampleScreens PUBLIC GraphicsUI::Core)
  if(MSVC AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    target_compile_options(GraphicsUIExampleScreens PRIVATE /utf-8)
  endif()
  add_executable(gui_core_screens screens_main.cpp)
  target_link_libraries(gui_core_screens PRIVATE GraphicsUIExampleScreens)
endif()

if(BUILD_TESTING)
  add_test(NAME core_example_lifetime_contracts COMMAND gui_core_settings --verify-lifetimes)
  add_test(NAME core_settings_style_contracts COMMAND gui_core_settings --verify-style)
  add_test(NAME core_settings_theme_preview_contracts COMMAND gui_core_settings --verify-theme-preview)
  add_test(NAME core_settings_value_contracts COMMAND gui_core_settings --verify-values)
  add_test(NAME core_settings_editing_contracts COMMAND gui_core_settings --verify-editing)
  add_test(NAME core_settings_composition_contracts COMMAND gui_core_settings --verify-composition)
  add_test(NAME core_settings_accessibility_contracts COMMAND gui_core_settings --verify-accessibility)
  add_test(NAME core_settings_layout_reuse_contracts COMMAND gui_core_settings --verify-layout-reuse)
  set_tests_properties(core_settings_layout_reuse_contracts PROPERTIES TIMEOUT 60)
  add_test(NAME core_inspector_contracts COMMAND gui_core_inspector --verify)
  add_test(NAME core_layout_debugger_contracts COMMAND gui_core_inspector --verify-layout)
  add_test(NAME core_binding_inspector_contracts COMMAND gui_core_inspector --verify-bindings)
  add_test(NAME core_virtual_list_contracts COMMAND gui_core_virtual_list)
  add_test(NAME core_data_view_scale_contracts COMMAND gui_core_data_views)
  add_test(NAME core_visual_effects_contracts COMMAND gui_core_visual_effects)
  if(TARGET gui_core_screens)
    foreach(screen IN ITEMS settings dashboard editor m1)
      add_test(NAME core_${screen}_fixture_contracts COMMAND gui_core_screens ${screen})
      set_tests_properties(core_${screen}_fixture_contracts PROPERTIES TIMEOUT 60)
    endforeach()
  endif()
  set_tests_properties(core_hello_world_snapshot_contracts core_settings_snapshot_contracts
    core_example_lifetime_contracts core_settings_style_contracts core_settings_theme_preview_contracts core_settings_value_contracts core_settings_editing_contracts
    core_settings_composition_contracts core_settings_accessibility_contracts core_virtual_list_contracts
    core_data_view_scale_contracts core_visual_effects_contracts core_inspector_contracts core_layout_debugger_contracts
    core_binding_inspector_contracts PROPERTIES TIMEOUT 60)
endif()
