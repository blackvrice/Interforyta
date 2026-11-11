find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(inputs "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_input.hpp")
set(source_header "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_source.hpp")
add_custom_command(OUTPUT "${inputs}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" --output "${inputs}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py"
    "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/fixtures/authoring-prototypes.json"
    "${PROJECT_SOURCE_DIR}/fixtures/settings.json" "${PROJECT_SOURCE_DIR}/fixtures/dashboard.json"
    "${PROJECT_SOURCE_DIR}/fixtures/tokens.json" "${PROJECT_SOURCE_DIR}/fixtures/editor.json"
  VERBATIM)
add_custom_command(OUTPUT "${source_header}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/embed_authoring_dsl.py"
    --directory "${CMAKE_CURRENT_SOURCE_DIR}" --output "${source_header}"
  DEPENDS settings.gui dashboard.gui "${PROJECT_SOURCE_DIR}/tools/embed_authoring_dsl.py" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py"
  VERBATIM)
add_library(gui_declarative_dsl INTERFACE)
target_include_directories(gui_declarative_dsl INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/prototypes/common"
  "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(gui_declarative_dsl INTERFACE GraphicsUI::Research)
add_executable(gui_authoring_declarative_dsl main.cpp "${inputs}" "${source_header}")
target_link_libraries(gui_authoring_declarative_dsl PRIVATE gui_declarative_dsl)
if(BUILD_TESTING)
  add_executable(gui_declarative_dsl_tests "${PROJECT_SOURCE_DIR}/tests/declarative_dsl_tests.cpp" "${inputs}" "${source_header}")
  target_link_libraries(gui_declarative_dsl_tests PRIVATE gui_declarative_dsl)
  add_dependencies(gui_declarative_dsl_tests gui_authoring_declarative_dsl)
  add_test(NAME declarative_dsl_language_contracts COMMAND gui_declarative_dsl_tests)
  add_test(NAME declarative_dsl_recording_acceptance
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
      --executable "$<TARGET_FILE:gui_authoring_declarative_dsl>" --candidate declarative-dsl
      --output "${PROJECT_BINARY_DIR}/dsl-results/$<CONFIG>" --unique-run)
  set_tests_properties(declarative_dsl_recording_acceptance PROPERTIES TIMEOUT 45)
endif()
