find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(inputs "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_input.hpp")
add_custom_command(OUTPUT "${inputs}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" --output "${inputs}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py"
    "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py"
    "${PROJECT_SOURCE_DIR}/tools/authoring_component_change.py" "${PROJECT_SOURCE_DIR}/fixtures/authoring-component-change.json"
    "${PROJECT_SOURCE_DIR}/fixtures/authoring-prototypes.json" "${PROJECT_SOURCE_DIR}/fixtures/settings.json"
    "${PROJECT_SOURCE_DIR}/fixtures/dashboard.json" "${PROJECT_SOURCE_DIR}/fixtures/tokens.json"
    "${PROJECT_SOURCE_DIR}/fixtures/editor.json"
  VERBATIM)
add_library(gui_cpp_builder INTERFACE)
target_include_directories(gui_cpp_builder INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/prototypes/common"
  "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(gui_cpp_builder INTERFACE GraphicsUI::Research)
add_executable(gui_authoring_cpp_builder main.cpp "${inputs}")
target_link_libraries(gui_authoring_cpp_builder PRIVATE gui_cpp_builder)
if(GUI_BUILD_COMPONENT_CHANGE)
  add_executable(gui_component_change_builder main.cpp "${inputs}")
  target_link_libraries(gui_component_change_builder PRIVATE gui_cpp_builder)
  target_compile_definitions(gui_component_change_builder PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
  add_dependencies(gui_component_change_builder gui_authoring_cpp_builder)
endif()
if(BUILD_TESTING)
  add_executable(gui_nested_state_builder nested_state_main.cpp "${inputs}" "${nested_input_header}")
  target_include_directories(gui_nested_state_builder PRIVATE "${PROJECT_BINARY_DIR}/generated")
  target_link_libraries(gui_nested_state_builder PRIVATE gui_cpp_builder)
  add_test(NAME nested_state_builder_engine_contracts COMMAND gui_nested_state_builder --self-test)
  add_test(NAME nested_state_builder_tool_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_nested_state_builder.py")
  add_test(NAME nested_state_builder_recording_acceptance
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_nested_state_builder.py"
      --executable "$<TARGET_FILE:gui_nested_state_builder>"
      --output "${PROJECT_BINARY_DIR}/nested-builder-results/$<CONFIG>" --unique-run)
  set_tests_properties(nested_state_builder_tool_contracts nested_state_builder_recording_acceptance PROPERTIES TIMEOUT 45)
  add_executable(gui_cpp_builder_tests "${PROJECT_SOURCE_DIR}/tests/cpp_builder_tests.cpp" "${inputs}")
  target_link_libraries(gui_cpp_builder_tests PRIVATE gui_cpp_builder)
  add_dependencies(gui_cpp_builder_tests gui_authoring_cpp_builder)
  add_test(NAME cpp_builder_engine_contracts COMMAND gui_cpp_builder_tests)
  add_test(NAME cpp_builder_recording_acceptance
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
      --executable "$<TARGET_FILE:gui_authoring_cpp_builder>" --candidate cpp-builder
      --output "${PROJECT_BINARY_DIR}/cpp-builder-results/$<CONFIG>" --unique-run)
  set_tests_properties(cpp_builder_recording_acceptance PROPERTIES TIMEOUT 45)
endif()
