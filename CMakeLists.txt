cmake_minimum_required(VERSION 3.25)
project(GraphicsUI VERSION 0.0.1 LANGUAGES CXX)
include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
option(GUI_BUILD_IMGUI "Build pinned Dear ImGui competitor experiment" OFF)
option(GUI_BUILD_RMLUI "Build pinned RmlUi competitor experiment" OFF)
option(GUI_BUILD_QT "Build Qt Quick competitor experiment" OFF)
option(GUI_BUILD_SLINT "Build Slint competitor experiment" OFF)
option(GUI_BUILD_SDK_PROBE "Build isolated GraphicsSDK adapter feasibility probe" OFF)
option(GUI_BUILD_CPP_BUILDER "Build independent C++ Builder research candidate" OFF)
option(GUI_BUILD_DECLARATIVE_DSL "Build independent interpreted DSL research candidate" OFF)
option(GUI_BUILD_DSL_AOT "Build the DSL-to-C++ ahead-of-time alternative" OFF)
option(GUI_BUILD_COMPONENT_CHANGE "Build registered component-change variants" OFF)
option(GUI_BUILD_DYNAMIC_LIST "Build headless dynamic list identity candidates" OFF)
include(cmake/SettingsExperiment.cmake)
include(cmake/RuntimeComponents.cmake)
add_library(GraphicsUIResearch INTERFACE)
add_library(GraphicsUI::Research ALIAS GraphicsUIResearch)
set_target_properties(GraphicsUIResearch PROPERTIES EXPORT_NAME Research)
target_compile_features(GraphicsUIResearch INTERFACE cxx_std_23)
target_include_directories(GraphicsUIResearch INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()
if(BUILD_TESTING)
  find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
  set(fixture_header "${CMAKE_CURRENT_BINARY_DIR}/generated/settings_fixture.hpp")
  add_custom_command(OUTPUT "${fixture_header}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/fixture_codegen.py" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures" --output "${fixture_header}"
    DEPENDS tools/fixture_codegen.py fixtures/settings.json fixtures/dashboard.json fixtures/editor.json fixtures/tokens.json
    VERBATIM)
  add_executable(gui_fixture_tests tests/fixture_tests.cpp "${fixture_header}")
  target_include_directories(gui_fixture_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_link_libraries(gui_fixture_tests PRIVATE GraphicsUI::Research)
  add_test(NAME fixture_contracts COMMAND gui_fixture_tests)
  add_executable(gui_settings_contract_tests tests/settings_contract_tests.cpp)
  gui_settings_contract(gui_settings_contract_tests)
  add_test(NAME settings_negative_contracts COMMAND gui_settings_contract_tests)
  add_test(NAME research_tools_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_research_tools.py")
  set_tests_properties(research_tools_contracts PROPERTIES TIMEOUT 90)
  add_test(NAME change_trial_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_change_trials.py")
  set_tests_properties(change_trial_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME debug_binding_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_debug_binding.py")
  set_tests_properties(debug_binding_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME runtime_startup_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runtime_startup.py")
  set_tests_properties(runtime_startup_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME runtime_list_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runtime_list.py")
  set_tests_properties(runtime_list_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME runtime_idle_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runtime_idle.py")
  set_tests_properties(runtime_idle_tool_contracts PROPERTIES TIMEOUT 30)
  add_executable(gui_runtime_components_tests tests/runtime_components_tests.cpp)
  gui_component_fixture(gui_runtime_components_tests)
  add_test(NAME runtime_components_model_contracts COMMAND gui_runtime_components_tests)
  add_test(NAME runtime_components_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runtime_components.py")
  set_tests_properties(runtime_components_tool_contracts PROPERTIES TIMEOUT 30)
  add_executable(gui_authoring_recording_tests tests/authoring_recording_tests.cpp)
  target_include_directories(gui_authoring_recording_tests PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common")
  target_link_libraries(gui_authoring_recording_tests PRIVATE GraphicsUI::Research)
  add_test(NAME authoring_recording_contracts COMMAND gui_authoring_recording_tests)
  add_test(NAME authoring_prototype_tool_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_authoring_prototypes.py"
      --recorder "$<TARGET_FILE:gui_authoring_recording_tests>")
  set_tests_properties(authoring_prototype_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME component_change_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_authoring_component_change.py")
  set_tests_properties(component_change_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME dynamic_list_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_authoring_dynamic_list.py")
  set_tests_properties(dynamic_list_tool_contracts PROPERTIES TIMEOUT 30)
  add_test(NAME authoring_scale_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_authoring_scale.py")
  set_tests_properties(authoring_scale_tool_contracts PROPERTIES TIMEOUT 30)
endif()
if(GUI_BUILD_CPP_BUILDER)
  add_subdirectory(prototypes/cpp-builder)
endif()
if(GUI_BUILD_DECLARATIVE_DSL OR GUI_BUILD_DSL_AOT)
  add_subdirectory(prototypes/declarative-dsl)
endif()
if(GUI_BUILD_DYNAMIC_LIST)
  include(cmake/DynamicList.cmake)
endif()
if(BUILD_TESTING AND GUI_BUILD_COMPONENT_CHANGE)
  foreach(mode IN ITEMS builder ast aot)
    if(TARGET gui_component_change_${mode})
      add_executable(gui_component_change_${mode}_tests tests/component_change_tests.cpp)
      target_compile_definitions(gui_component_change_${mode}_tests PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
      if(mode STREQUAL "builder")
        target_compile_definitions(gui_component_change_${mode}_tests PRIVATE GUI_COMPONENT_BUILDER)
        target_link_libraries(gui_component_change_${mode}_tests PRIVATE gui_cpp_builder)
      else()
        target_link_libraries(gui_component_change_${mode}_tests PRIVATE gui_declarative_dsl)
        if(mode STREQUAL "aot")
          target_compile_definitions(gui_component_change_${mode}_tests PRIVATE GUI_DSL_AOT)
        endif()
      endif()
      add_dependencies(gui_component_change_${mode}_tests gui_component_change_${mode})
      add_test(NAME component_change_${mode}_lifetime COMMAND gui_component_change_${mode}_tests)
      if(mode STREQUAL "builder")
        set(change_candidate cpp-builder)
        set(change_variant)
      else()
        set(change_candidate declarative-dsl)
        if(mode STREQUAL "aot")
          set(change_variant --variant cpp-aot)
        else()
          set(change_variant --variant ast-interpreter)
        endif()
      endif()
      add_test(NAME component_change_${mode}_acceptance
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
          --executable "$<TARGET_FILE:gui_component_change_${mode}>" --candidate "${change_candidate}" ${change_variant}
          --component-change --output "${PROJECT_BINARY_DIR}/component-change-${mode}/$<CONFIG>" --unique-run)
      set_tests_properties(component_change_${mode}_acceptance PROPERTIES TIMEOUT 45)
    endif()
  endforeach()
endif()
foreach(pair IN ITEMS "IMGUI;dear-imgui" "RMLUI;rmlui" "QT;qt-quick" "SLINT;slint")
  list(GET pair 0 opt)
  list(GET pair 1 dir)
  if(GUI_BUILD_${opt})
    add_subdirectory(benchmarks/competitors/${dir})
  endif()
endforeach()
if(BUILD_TESTING AND TARGET gui_components_qt AND TARGET gui_components_slint
    AND TARGET gui_components_imgui AND TARGET gui_components_rmlui)
  add_test(NAME runtime_components_native_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_runtime_components.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>" --qt-prefix "${Qt6_DIR}/../../.."
      --output "${PROJECT_BINARY_DIR}/component-results/$<CONFIG>" --unique-run)
  set_tests_properties(runtime_components_native_contracts PROPERTIES TIMEOUT 240)
  add_test(NAME runtime_components_frame_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_runtime_components.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>" --qt-prefix "${Qt6_DIR}/../../.."
      --output "${PROJECT_BINARY_DIR}/component-frame-results/$<CONFIG>" --unique-run --frames)
  set_tests_properties(runtime_components_frame_contracts PROPERTIES TIMEOUT 240)
  if(WIN32)
    add_test(NAME runtime_components_preview_contracts
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_runtime_components.py"
        --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>" --qt-prefix "${Qt6_DIR}/../../.."
        --output "${PROJECT_BINARY_DIR}/component-preview-results/$<CONFIG>" --unique-run --preview-check)
    set_tests_properties(runtime_components_preview_contracts PROPERTIES TIMEOUT 240)
  endif()
endif()
if(BUILD_TESTING AND GUI_BUILD_QT AND GUI_BUILD_SLINT AND GUI_BUILD_IMGUI AND GUI_BUILD_RMLUI)
  # Explicitly opt in: requires an interactive Windows desktop and Qt runtime paths.
  add_test(NAME settings_framework_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_settings.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>"
      --output "${PROJECT_BINARY_DIR}/settings-results/$<CONFIG>"
      --unique-run
      --qt-prefix "${Qt6_DIR}/../../..")
  set_tests_properties(settings_framework_contracts PROPERTIES RUN_SERIAL TRUE TIMEOUT 150)
  add_test(NAME dashboard_framework_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_dashboard.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>"
      --output "${PROJECT_BINARY_DIR}/dashboard-results/$<CONFIG>" --unique-run
      --qt-prefix "${Qt6_DIR}/../../..")
  set_tests_properties(dashboard_framework_contracts PROPERTIES RUN_SERIAL TRUE TIMEOUT 150)
  add_test(NAME editor_framework_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_editor.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>"
      --output "${PROJECT_BINARY_DIR}/editor-results/$<CONFIG>" --unique-run
      --qt-prefix "${Qt6_DIR}/../../..")
  set_tests_properties(editor_framework_contracts PROPERTIES RUN_SERIAL TRUE TIMEOUT 150)
  add_test(NAME m1_framework_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_m1_matrix.py"
      --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>"
      --output "${PROJECT_BINARY_DIR}/m1-results/$<CONFIG>" --unique-run
      --qt-prefix "${Qt6_DIR}/../../..")
  set_tests_properties(m1_framework_contracts PROPERTIES RUN_SERIAL TRUE TIMEOUT 150)
endif()
if(GUI_BUILD_SDK_PROBE)
  add_subdirectory(prototypes/renderer-adapter)
endif()
install(TARGETS GraphicsUIResearch EXPORT GraphicsUIResearchTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT GraphicsUIResearchTargets NAMESPACE GraphicsUI:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GraphicsUIResearch)
configure_package_config_file(cmake/GraphicsUIResearchConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/GraphicsUIResearchConfig.cmake INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GraphicsUIResearch)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/GraphicsUIResearchConfigVersion.cmake VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/GraphicsUIResearchConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/GraphicsUIResearchConfigVersion.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/GraphicsUIResearch)
