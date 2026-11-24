add_library(gui_phase3_editor STATIC editor_document.cpp)
target_link_libraries(gui_phase3_editor PUBLIC gui_declarative_dsl)

add_executable(gui_phase3_markup main.cpp)
target_link_libraries(gui_phase3_markup PRIVATE gui_phase3_editor)
target_compile_definitions(gui_phase3_markup PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
add_dependencies(gui_phase3_markup gui_dsl_domain_inputs)
add_executable(gui_phase3_designer designer.cpp)
target_link_libraries(gui_phase3_designer PRIVATE gui_phase3_editor)
add_dependencies(gui_phase3_designer gui_dsl_domain_inputs)
add_executable(gui_phase3_nested_editor nested_editor.cpp nested_editor_properties.cpp)
target_link_libraries(gui_phase3_nested_editor PRIVATE gui_declarative_dsl)
add_dependencies(gui_phase3_nested_editor gui_dsl_domain_inputs)
if(WIN32)
  add_executable(gui_phase3_selected_api selected_api.cpp selected_api_views.cpp
    "../platform-input/input.cpp")
  target_link_libraries(gui_phase3_selected_api PRIVATE gui_declarative_dsl)
  target_compile_definitions(gui_phase3_selected_api PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
  add_dependencies(gui_phase3_selected_api gui_dsl_domain_inputs)
endif()
if(GUI_BUILD_LIFECYCLE_STUDY)
  add_executable(gui_phase3_integrated_lifetime integrated_lifetime.cpp selected_api_views.cpp)
  target_include_directories(gui_phase3_integrated_lifetime PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/cpp-builder")
  target_link_libraries(gui_phase3_integrated_lifetime PRIVATE gui_declarative_dsl Threads::Threads)
  target_compile_definitions(gui_phase3_integrated_lifetime PRIVATE GUI_AUTHORING_COMPONENT_CHANGE)
  add_dependencies(gui_phase3_integrated_lifetime gui_dsl_domain_inputs)
endif()
if(TARGET gui_cpp_builder AND TARGET gui_hybrid)
  add_executable(gui_phase3_nested_builder nested_editor_builder.cpp nested_editor_properties.cpp)
  target_link_libraries(gui_phase3_nested_builder PRIVATE gui_cpp_builder)
  add_dependencies(gui_phase3_nested_builder gui_authoring_cpp_builder)

  add_executable(gui_phase3_nested_hybrid nested_editor_hybrid.cpp nested_editor_properties.cpp)
  target_link_libraries(gui_phase3_nested_hybrid PRIVATE gui_hybrid)
endif()
if(BUILD_TESTING)
  if(TARGET gui_phase3_integrated_lifetime)
    add_test(NAME phase3_integrated_lifetime_contracts
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_integrated_lifetime.py"
        --executable "$<TARGET_FILE:gui_phase3_integrated_lifetime>" --check)
    set_tests_properties(phase3_integrated_lifetime_contracts PROPERTIES TIMEOUT 60)
  endif()
  if(TARGET gui_phase3_selected_api)
    add_test(NAME phase3_selected_api_contracts
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_selected_api.py"
        --executable "$<TARGET_FILE:gui_phase3_selected_api>" --check)
    set_tests_properties(phase3_selected_api_contracts PROPERTIES TIMEOUT 90)
  endif()
  add_test(NAME phase3_markup_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_markup.py"
      --executable "$<TARGET_FILE:gui_phase3_markup>" --check)
  set_tests_properties(phase3_markup_contracts PROPERTIES TIMEOUT 60)
  add_test(NAME phase3_assessment_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_phase3_assessment.py")
  add_test(NAME phase3_sensitivity_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_phase3_sensitivity.py")
  add_test(NAME phase3_quality_gates_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_phase3_quality_gates.py")
  add_test(NAME phase3_designer_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_designer.py"
      --executable "$<TARGET_FILE:gui_phase3_designer>" --check)
  set_tests_properties(phase3_designer_contracts PROPERTIES TIMEOUT 60)
  add_test(NAME phase3_nested_editor_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_nested_editor.py"
      --executable "$<TARGET_FILE:gui_phase3_nested_editor>" --check)
  set_tests_properties(phase3_nested_editor_contracts PROPERTIES TIMEOUT 60)
  if(TARGET gui_phase3_nested_builder)
    add_test(NAME phase3_assessment_evidence_contracts
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_assessment_evidence.py"
        --builder "$<TARGET_FILE:gui_phase3_nested_builder>" --hybrid "$<TARGET_FILE:gui_phase3_nested_hybrid>"
        --nested "$<TARGET_FILE:gui_phase3_nested_editor>" --check)
    set_tests_properties(phase3_assessment_evidence_contracts PROPERTIES TIMEOUT 60)
  endif()
  if(TARGET gui_phase3_nested_builder AND TARGET gui_component_change_ast)
    add_test(NAME phase3_authoring_matrix_contracts
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/run_phase3_authoring_matrix.py"
        --builder "$<TARGET_FILE:gui_phase3_nested_builder>" --hybrid "$<TARGET_FILE:gui_phase3_nested_hybrid>"
        --nested "$<TARGET_FILE:gui_phase3_nested_editor>" --markup "$<TARGET_FILE:gui_phase3_markup>"
        --c2-builder "$<TARGET_FILE:gui_component_change_builder>" --c2-dsl "$<TARGET_FILE:gui_component_change_ast>"
        --c2-hybrid "$<TARGET_FILE:gui_component_change_hybrid>" --check)
    set_tests_properties(phase3_authoring_matrix_contracts PROPERTIES TIMEOUT 60)
  endif()
endif()
