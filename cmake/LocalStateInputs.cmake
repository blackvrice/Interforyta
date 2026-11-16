find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(local_input "${PROJECT_BINARY_DIR}/generated/local_state_input.hpp")
set(local_source "${PROJECT_BINARY_DIR}/generated/local_state_source.hpp")
set(local_input_stamp "${PROJECT_BINARY_DIR}/generated/local_state_input.stamp")
set(local_source_stamp "${PROJECT_BINARY_DIR}/generated/local_state_source.stamp")
add_custom_command(OUTPUT "${local_input_stamp}"
  BYPRODUCTS "${local_input}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_local_state.py" --generate --output "${local_input}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${local_input_stamp}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_local_state.py" "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py"
    "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/tools/run_experiment.py" "${PROJECT_SOURCE_DIR}/fixtures/authoring-local-state.json"
  VERBATIM)
add_custom_target(gui_local_state_domain_inputs DEPENDS "${local_input_stamp}")
add_custom_command(OUTPUT "${local_source_stamp}"
  BYPRODUCTS "${local_source}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_local_state.py" --embed --output "${local_source}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${local_source_stamp}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_local_state.py" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py"
    "${PROJECT_SOURCE_DIR}/prototypes/declarative-dsl/local_state.gui"
  VERBATIM)
add_custom_target(gui_local_state_source_inputs DEPENDS "${local_source_stamp}")
