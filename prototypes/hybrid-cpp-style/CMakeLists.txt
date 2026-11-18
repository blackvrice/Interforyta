find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(inputs "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_input.hpp")
add_custom_command(OUTPUT "${inputs}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" --output "${inputs}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py"
    "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/tools/authoring_component_change.py"
    "${PROJECT_SOURCE_DIR}/fixtures/authoring-prototypes.json" "${PROJECT_SOURCE_DIR}/fixtures/settings.json"
    "${PROJECT_SOURCE_DIR}/fixtures/dashboard.json" "${PROJECT_SOURCE_DIR}/fixtures/tokens.json"
    "${PROJECT_SOURCE_DIR}/fixtures/authoring-component-change.json" "${PROJECT_SOURCE_DIR}/fixtures/editor.json"
  VERBATIM)
add_custom_target(gui_hybrid_domain_inputs DEPENDS "${inputs}")
add_library(gui_hybrid INTERFACE)
target_link_libraries(gui_hybrid INTERFACE GraphicsUI::Research)
target_include_directories(gui_hybrid INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/prototypes/common" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(gui_hybrid INTERFACE GUI_HYBRID_DEFAULT_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/default.gstyle"
  GUI_HYBRID_CHANGE_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/component_change.gstyle"
  GUI_HYBRID_DYNAMIC_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/dynamic_list.gstyle"
  GUI_HYBRID_LOCAL_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/local_state.gstyle")
add_executable(gui_authoring_hybrid_cpp_style main.cpp)
target_link_libraries(gui_authoring_hybrid_cpp_style PRIVATE gui_hybrid)
add_dependencies(gui_authoring_hybrid_cpp_style gui_hybrid_domain_inputs)
if(GUI_BUILD_COMPONENT_CHANGE)
  add_executable(gui_component_change_hybrid main.cpp)
  target_link_libraries(gui_component_change_hybrid PRIVATE gui_hybrid)
  target_compile_definitions(gui_component_change_hybrid PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
  add_dependencies(gui_component_change_hybrid gui_hybrid_domain_inputs)
endif()
if(BUILD_TESTING)
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/nested_state.gstyle" nested_style_sha)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/nested_state.gstyle")
  add_executable(gui_nested_state_hybrid nested_state_main.cpp "${nested_input_header}")
  target_link_libraries(gui_nested_state_hybrid PRIVATE gui_hybrid)
  target_include_directories(gui_nested_state_hybrid PRIVATE "${PROJECT_BINARY_DIR}/generated")
  target_compile_definitions(gui_nested_state_hybrid PRIVATE GUI_HYBRID_NESTED_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/nested_state.gstyle" GUI_HYBRID_NESTED_STYLE_SHA="${nested_style_sha}")
  add_dependencies(gui_nested_state_hybrid gui_hybrid_domain_inputs)
  add_test(NAME nested_hybrid_engine_contracts COMMAND gui_nested_state_hybrid --self-test)
  add_test(NAME nested_hybrid_recording_acceptance COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_nested_state.py"
    --executable "$<TARGET_FILE:gui_nested_state_hybrid>" --mode hybrid --output "${PROJECT_BINARY_DIR}/nested-hybrid-results/$<CONFIG>" --unique-run)
  set_tests_properties(nested_hybrid_recording_acceptance PROPERTIES TIMEOUT 45)
  file(SHA256 "${PROJECT_SOURCE_DIR}/fixtures/hybrid-style-reload.json" reload_sha)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/fixtures/hybrid-style-reload.json")
  add_executable(gui_hybrid_style_probe style_probe.cpp)
  target_link_libraries(gui_hybrid_style_probe PRIVATE gui_hybrid)
  target_compile_definitions(gui_hybrid_style_probe PRIVATE GUI_HYBRID_RELOAD_SHA="${reload_sha}")
  add_dependencies(gui_hybrid_style_probe gui_hybrid_domain_inputs)
  add_executable(gui_hybrid_tests "${PROJECT_SOURCE_DIR}/tests/hybrid_cpp_style_tests.cpp")
  target_link_libraries(gui_hybrid_tests PRIVATE gui_hybrid)
  add_dependencies(gui_hybrid_tests gui_hybrid_domain_inputs)
  add_test(NAME hybrid_engine_style_contracts COMMAND gui_hybrid_tests)
  if(GUI_BUILD_COMPONENT_CHANGE)
    add_executable(gui_hybrid_component_style_tests "${PROJECT_SOURCE_DIR}/tests/hybrid_component_style_tests.cpp")
    target_link_libraries(gui_hybrid_component_style_tests PRIVATE gui_hybrid)
    target_compile_definitions(gui_hybrid_component_style_tests PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
    add_dependencies(gui_hybrid_component_style_tests gui_hybrid_domain_inputs)
    add_test(NAME hybrid_component_style_contracts COMMAND gui_hybrid_component_style_tests)
  endif()
  add_test(NAME hybrid_tool_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_hybrid_style.py")
  add_test(NAME hybrid_recording_acceptance COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
    --executable "$<TARGET_FILE:gui_authoring_hybrid_cpp_style>" --candidate hybrid-cpp-style --unique-run --output "${PROJECT_BINARY_DIR}/hybrid-results/$<CONFIG>")
  add_test(NAME hybrid_reload_acceptance COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_hybrid_style.py"
    --build "${PROJECT_BINARY_DIR}" --configuration "$<CONFIG>" --unique-run --output "${PROJECT_BINARY_DIR}/hybrid-reload-results/$<CONFIG>")
  set_tests_properties(hybrid_recording_acceptance hybrid_reload_acceptance PROPERTIES TIMEOUT 45)
endif()
