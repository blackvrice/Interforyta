function(gui_settings_contract target)
  find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
  set(generated "${PROJECT_BINARY_DIR}/settings-generated")
  if(NOT TARGET gui_settings_assets)
    add_custom_command(OUTPUT "${generated}/settings_style.hpp" "${generated}/settings.tokens.rcss" "${generated}/settings_fixture.hpp" "${generated}/dashboard_fixture.hpp" "${generated}/editor_fixture.hpp" "${generated}/m1_fixture.hpp"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/settings_assets.py" --fixtures "${PROJECT_SOURCE_DIR}/fixtures" --output "${generated}"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" --fixtures "${PROJECT_SOURCE_DIR}/fixtures" --output "${generated}/settings_fixture.hpp"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/dashboard_assets.py" --fixtures "${PROJECT_SOURCE_DIR}/fixtures" --output "${generated}/dashboard_fixture.hpp"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/editor_assets.py" --fixtures "${PROJECT_SOURCE_DIR}/fixtures" --output "${generated}/editor_fixture.hpp"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/m1_assets.py" --fixtures "${PROJECT_SOURCE_DIR}/fixtures" --output "${generated}/m1_fixture.hpp"
      DEPENDS "${PROJECT_SOURCE_DIR}/tools/settings_assets.py" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/fixtures/settings-presentation.json" "${PROJECT_SOURCE_DIR}/fixtures/settings.json" "${PROJECT_SOURCE_DIR}/fixtures/tokens.json" "${PROJECT_SOURCE_DIR}/fixtures/dashboard.json" "${PROJECT_SOURCE_DIR}/fixtures/editor.json"
      DEPENDS "${PROJECT_SOURCE_DIR}/tools/dashboard_assets.py" "${PROJECT_SOURCE_DIR}/tools/editor_assets.py" "${PROJECT_SOURCE_DIR}/tools/m1_assets.py" "${PROJECT_SOURCE_DIR}/fixtures/m1-dashboard.json"
      VERBATIM)
    add_custom_target(gui_settings_assets DEPENDS "${generated}/settings_style.hpp" "${generated}/settings_fixture.hpp" "${generated}/settings.tokens.rcss" "${generated}/dashboard_fixture.hpp" "${generated}/editor_fixture.hpp" "${generated}/m1_fixture.hpp")
  endif()
  add_dependencies(${target} gui_settings_assets)
  target_include_directories(${target} PRIVATE "${generated}")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research)
  target_compile_definitions(${target} PRIVATE GUI_RML_STYLE="${generated}/settings.tokens.rcss")
endfunction()
