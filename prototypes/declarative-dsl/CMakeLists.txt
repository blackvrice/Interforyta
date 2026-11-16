find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(inputs "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_input.hpp")
set(source_header "${CMAKE_CURRENT_BINARY_DIR}/generated/authoring_source.hpp")
add_custom_command(OUTPUT "${inputs}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" --output "${inputs}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_inputs.py" "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py"
    "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/fixtures/authoring-prototypes.json"
    "${PROJECT_SOURCE_DIR}/fixtures/settings.json" "${PROJECT_SOURCE_DIR}/fixtures/dashboard.json"
    "${PROJECT_SOURCE_DIR}/fixtures/tokens.json" "${PROJECT_SOURCE_DIR}/fixtures/editor.json"
    "${PROJECT_SOURCE_DIR}/tools/authoring_component_change.py" "${PROJECT_SOURCE_DIR}/fixtures/authoring-component-change.json"
  VERBATIM)
add_custom_command(OUTPUT "${source_header}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/embed_authoring_dsl.py"
    --directory "${CMAKE_CURRENT_SOURCE_DIR}" --output "${source_header}"
  DEPENDS settings.gui dashboard.gui dashboard_change.gui dynamic_list.gui "${PROJECT_SOURCE_DIR}/tools/embed_authoring_dsl.py" "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py"
  VERBATIM)
add_library(gui_declarative_dsl INTERFACE)
if(GUI_DSL_USE_SHARED_SCOPES)
  target_compile_definitions(gui_declarative_dsl INTERFACE GUI_DSL_DEFAULT_SHARED_SCOPES)
endif()
target_include_directories(gui_declarative_dsl INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/prototypes/common"
  "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(gui_declarative_dsl INTERFACE GraphicsUI::Research)
add_executable(gui_authoring_declarative_dsl main.cpp "${inputs}" "${source_header}")
target_link_libraries(gui_authoring_declarative_dsl PRIVATE gui_declarative_dsl)
add_custom_target(gui_dsl_domain_inputs DEPENDS "${inputs}")
add_custom_target(gui_dsl_source_inputs DEPENDS "${source_header}")
add_custom_target(gui_dsl_inputs)
add_dependencies(gui_dsl_inputs gui_dsl_domain_inputs gui_dsl_source_inputs)
add_dependencies(gui_authoring_declarative_dsl gui_dsl_inputs)
if(GUI_BUILD_DSL_AOT)
  add_executable(gui_dsl_codegen codegen.cpp)
  target_link_libraries(gui_dsl_codegen PRIVATE gui_declarative_dsl)
  add_dependencies(gui_dsl_codegen gui_dsl_domain_inputs)
  set(renderers "${CMAKE_CURRENT_BINARY_DIR}/generated/generated_renderers.hpp")
  set(source_map "${renderers}.map.json")
  set(renderers_stamp "${CMAKE_CURRENT_BINARY_DIR}/generated/renderers.stamp")
  set(dsl_sources "${CMAKE_CURRENT_SOURCE_DIR}/settings.gui" "${CMAKE_CURRENT_SOURCE_DIR}/dashboard.gui")
  if(GUI_BUILD_COMPONENT_CHANGE)
    list(APPEND dsl_sources "${CMAKE_CURRENT_SOURCE_DIR}/dashboard_change.gui")
  endif()
  if(GUI_BUILD_DYNAMIC_LIST)
    list(APPEND dsl_sources "${CMAKE_CURRENT_SOURCE_DIR}/dynamic_list.gui")
  endif()
  if(BUILD_TESTING)
    list(APPEND dsl_sources "${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_contract.gui")
    list(APPEND dsl_sources "${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_component.gui")
    list(APPEND dsl_sources "${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_argument.gui")
    list(APPEND dsl_sources "${CMAKE_CURRENT_SOURCE_DIR}/scope_boundary.gui")
    list(APPEND dsl_sources "${CMAKE_CURRENT_SOURCE_DIR}/empty_schema.gui")
  endif()
  set(map_sources)
  foreach(source IN LISTS dsl_sources)
    list(APPEND map_sources --source "${source}")
  endforeach()
  add_custom_command(OUTPUT "${renderers_stamp}"
    BYPRODUCTS "${renderers}" "${source_map}"
    COMMAND "$<TARGET_FILE:gui_dsl_codegen>" --output "${renderers}" ${dsl_sources}
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/dsl_source_map.py" --seal --header "${renderers}" --map "${source_map}" ${map_sources}
    COMMAND "${CMAKE_COMMAND}" -E touch "${renderers_stamp}"
    DEPENDS gui_dsl_codegen ${dsl_sources} "${PROJECT_SOURCE_DIR}/tools/dsl_source_map.py" VERBATIM)
  add_custom_target(gui_dsl_renderers DEPENDS "${renderers_stamp}")
  add_executable(gui_authoring_dsl_aot main.cpp)
  target_compile_definitions(gui_authoring_dsl_aot PRIVATE GUI_DSL_AOT)
  target_link_libraries(gui_authoring_dsl_aot PRIVATE gui_declarative_dsl)
  add_dependencies(gui_authoring_dsl_aot gui_dsl_renderers)
  if(GUI_BUILD_COMPONENT_CHANGE)
    add_executable(gui_component_change_aot main.cpp)
    target_compile_definitions(gui_component_change_aot PRIVATE GUI_DSL_AOT GUI_AUTHORING_COMPONENT_CHANGE)
    target_link_libraries(gui_component_change_aot PRIVATE gui_declarative_dsl)
    add_dependencies(gui_component_change_aot gui_dsl_renderers)
  endif()
  foreach(mode IN ITEMS ast aot)
    add_executable(gui_dsl_${mode}_bench bench.cpp)
    target_link_libraries(gui_dsl_${mode}_bench PRIVATE gui_declarative_dsl)
    file(SHA256 "${PROJECT_SOURCE_DIR}/fixtures/dsl-execution.json" profile_sha)
    target_compile_definitions(gui_dsl_${mode}_bench PRIVATE GUI_DSL_PROFILE_SHA="${profile_sha}")
    if(WIN32)
      target_link_libraries(gui_dsl_${mode}_bench PRIVATE Psapi)
    endif()
    if(mode STREQUAL "aot")
      target_compile_definitions(gui_dsl_${mode}_bench PRIVATE GUI_DSL_AOT)
      add_dependencies(gui_dsl_${mode}_bench gui_dsl_renderers)
    else()
      add_dependencies(gui_dsl_${mode}_bench gui_dsl_inputs)
    endif()
  endforeach()
  if(BUILD_TESTING)
    add_executable(gui_dsl_aot_tests "${PROJECT_SOURCE_DIR}/tests/dsl_aot_tests.cpp")
    target_compile_definitions(gui_dsl_aot_tests PRIVATE GUI_AOT_CONTRACT_PATH="${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_contract.gui")
    target_compile_definitions(gui_dsl_aot_tests PRIVATE GUI_AOT_COMPONENT_PATH="${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_component.gui")
    target_compile_definitions(gui_dsl_aot_tests PRIVATE GUI_AOT_ARGUMENT_PATH="${PROJECT_SOURCE_DIR}/tests/dsl-aot/aot_argument.gui")
    target_link_libraries(gui_dsl_aot_tests PRIVATE gui_declarative_dsl)
    add_dependencies(gui_dsl_aot_tests gui_dsl_renderers)
    add_test(NAME dsl_aot_equivalence_contracts COMMAND gui_dsl_aot_tests)
    add_test(NAME dsl_aot_codegen_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_dsl_codegen.py"
      --generator "$<TARGET_FILE:gui_dsl_codegen>")
    add_test(NAME dsl_aot_source_mapping_contracts COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_dsl_source_map.py"
      --generator "$<TARGET_FILE:gui_dsl_codegen>")
    set_tests_properties(dsl_aot_source_mapping_contracts PROPERTIES TIMEOUT 90)
    add_test(NAME dsl_aot_recording_acceptance
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
        --executable "$<TARGET_FILE:gui_authoring_dsl_aot>" --candidate declarative-dsl --variant cpp-aot
        --output "${PROJECT_BINARY_DIR}/aot-results/$<CONFIG>" --unique-run)
    set_tests_properties(dsl_aot_recording_acceptance PROPERTIES TIMEOUT 45)
  endif()
endif()
if(GUI_BUILD_COMPONENT_CHANGE)
  add_executable(gui_component_change_ast main.cpp)
  target_link_libraries(gui_component_change_ast PRIVATE gui_declarative_dsl)
  target_compile_definitions(gui_component_change_ast PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
  add_dependencies(gui_component_change_ast gui_dsl_inputs)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/fixtures/dsl-execution.json")
if(BUILD_TESTING)
  add_executable(gui_dsl_component_tests "${PROJECT_SOURCE_DIR}/tests/dsl_component_tests.cpp")
  target_link_libraries(gui_dsl_component_tests PRIVATE gui_declarative_dsl)
  add_dependencies(gui_dsl_component_tests gui_dsl_inputs)
  add_test(NAME dsl_named_component_contracts COMMAND gui_dsl_component_tests)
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
