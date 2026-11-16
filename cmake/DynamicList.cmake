find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(dynamic_input "${PROJECT_BINARY_DIR}/generated/dynamic_input.hpp")
set(dynamic_input_stamp "${PROJECT_BINARY_DIR}/generated/dynamic_input.stamp")
add_custom_command(OUTPUT "${dynamic_input_stamp}"
  BYPRODUCTS "${dynamic_input}"
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/authoring_dynamic_list.py" --output "${dynamic_input}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${dynamic_input_stamp}"
  DEPENDS "${PROJECT_SOURCE_DIR}/tools/authoring_dynamic_list.py" "${PROJECT_SOURCE_DIR}/tools/authoring_prototypes.py"
    "${PROJECT_SOURCE_DIR}/tools/fixture_codegen.py" "${PROJECT_SOURCE_DIR}/tools/run_experiment.py"
    "${PROJECT_SOURCE_DIR}/fixtures/authoring-dynamic-list.json" "${PROJECT_SOURCE_DIR}/fixtures/tokens.json"
  VERBATIM)
add_custom_target(gui_dynamic_domain_inputs DEPENDS "${dynamic_input_stamp}")
foreach(mode IN ITEMS builder ast aot)
  if((mode STREQUAL "builder" AND TARGET gui_cpp_builder) OR (NOT mode STREQUAL "builder" AND TARGET gui_declarative_dsl))
    if(mode STREQUAL "aot" AND NOT TARGET gui_dsl_renderers)
      continue()
    endif()
    add_executable(gui_dynamic_list_${mode} "${PROJECT_SOURCE_DIR}/prototypes/common/dynamic_list_main.cpp")
    target_include_directories(gui_dynamic_list_${mode} PRIVATE "${PROJECT_BINARY_DIR}/generated")
    add_dependencies(gui_dynamic_list_${mode} gui_dynamic_domain_inputs)
    if(mode STREQUAL "builder")
      target_link_libraries(gui_dynamic_list_${mode} PRIVATE gui_cpp_builder)
      target_compile_definitions(gui_dynamic_list_${mode} PRIVATE GUI_DYNAMIC_BUILDER)
      add_dependencies(gui_dynamic_list_${mode} gui_authoring_cpp_builder)
      set(dynamic_candidate cpp-builder)
      set(dynamic_variant)
    else()
      target_link_libraries(gui_dynamic_list_${mode} PRIVATE gui_declarative_dsl)
      set(dynamic_candidate declarative-dsl)
      if(mode STREQUAL "aot")
        target_compile_definitions(gui_dynamic_list_${mode} PRIVATE GUI_DSL_AOT)
        add_dependencies(gui_dynamic_list_${mode} gui_dsl_renderers)
        set(dynamic_variant --variant cpp-aot)
      else()
        add_dependencies(gui_dynamic_list_${mode} gui_dsl_inputs)
        set(dynamic_variant --variant ast-interpreter)
      endif()
    endif()
    if(BUILD_TESTING)
      add_test(NAME dynamic_list_${mode}_acceptance
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_authoring_candidate.py"
          --executable "$<TARGET_FILE:gui_dynamic_list_${mode}>" --candidate "${dynamic_candidate}" ${dynamic_variant}
          --dynamic-list --output "${PROJECT_BINARY_DIR}/dynamic-list-${mode}/$<CONFIG>" --unique-run)
      set_tests_properties(dynamic_list_${mode}_acceptance PROPERTIES TIMEOUT 45)
    endif()
  endif()
endforeach()
