find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(header "${generated}/layout.generated.hpp")
set(intermediate "${generated}/layout.gui")
set(source_map "${generated}/layout.map.json")
set(stamp "${generated}/layout.stamp")
set(compiler "${PROJECT_SOURCE_DIR}/tools/gxmlc.py")
set(markup "${CMAKE_CURRENT_SOURCE_DIR}/settings.gxml")
set(style "${CMAKE_CURRENT_SOURCE_DIR}/settings.gcss")
add_custom_command(OUTPUT "${stamp}"
  BYPRODUCTS "${header}" "${intermediate}" "${source_map}"
  COMMAND "${Python3_EXECUTABLE}" "${compiler}" --markup "${markup}" --style "${style}"
    --codegen "$<TARGET_FILE:gui_dsl_codegen>" --output "${generated}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
  DEPENDS gui_dsl_codegen "${compiler}" "${PROJECT_SOURCE_DIR}/tools/gxml_schema.py"
    "${PROJECT_SOURCE_DIR}/tools/gcss_syntax.py" "${markup}" "${style}"
  VERBATIM)
add_custom_target(gui_gxml_sources DEPENDS "${stamp}")

add_executable(gui_gxml_study main.cpp)
# Keep the generated header tracked even when Ninja cannot decode localized MSVC include notices.
set_property(SOURCE main.cpp APPEND PROPERTY OBJECT_DEPENDS "${header}")
target_include_directories(gui_gxml_study PRIVATE "${generated}")
target_link_libraries(gui_gxml_study PRIVATE gui_declarative_dsl)
add_dependencies(gui_gxml_study gui_gxml_sources)

set(core_header "${generated}/core.generated.hpp")
set(core_ir "${generated}/core.guir")
set(core_markup "${CMAKE_CURRENT_SOURCE_DIR}/core-settings.gxml")
set(core_style "${CMAKE_CURRENT_SOURCE_DIR}/core-settings.gcss")
set(core_model "${CMAKE_CURRENT_SOURCE_DIR}/registered.model.json")
set(core_tools "${PROJECT_SOURCE_DIR}/tools")
set(core_stamp "${generated}/core.stamp")
set(core_inputs "${compiler}" "${core_tools}/gxml_schema.py" "${core_tools}/gxml_core.py" "${core_tools}/gcss_syntax.py"
  "${core_tools}/gcss_core.py" "${core_markup}" "${core_style}" "${core_model}")
add_custom_command(OUTPUT "${core_stamp}"
  BYPRODUCTS "${core_header}"
  COMMAND "${Python3_EXECUTABLE}" "${compiler}" --compile-core --markup "${core_markup}" --style "${core_style}"
    --model "${core_model}" --output "${core_header}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${core_stamp}"
  DEPENDS ${core_inputs}
  VERBATIM)
set(ir_stamp "${generated}/core-ir.stamp")
add_custom_command(OUTPUT "${ir_stamp}"
  BYPRODUCTS "${core_ir}"
  COMMAND "${Python3_EXECUTABLE}" "${compiler}" --compile-ir --markup "${core_markup}" --style "${core_style}"
    --model "${core_model}" --output "${core_ir}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${ir_stamp}"
  DEPENDS ${core_inputs} "${core_tools}/gxml_ir.py"
  VERBATIM)
add_custom_target(gui_gxml_core_sources DEPENDS "${core_stamp}" "${ir_stamp}")
add_executable(gui_gxml_core_document core_document.cpp)
set_property(SOURCE core_document.cpp APPEND PROPERTY OBJECT_DEPENDS "${core_header}" "${CMAKE_CURRENT_SOURCE_DIR}/settings_model.hpp")
target_include_directories(gui_gxml_core_document PRIVATE "${generated}")
target_link_libraries(gui_gxml_core_document PRIVATE GraphicsUI::Core)
add_dependencies(gui_gxml_core_document gui_gxml_core_sources)

add_executable(gui_gxml_designer_preview designer_preview.cpp)
target_link_libraries(gui_gxml_designer_preview PRIVATE GraphicsUI::Core)

if(BUILD_TESTING)
  add_test(NAME gxml_compiler_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_gxml_compiler.py"
      --codegen "$<TARGET_FILE:gui_dsl_codegen>" --executable "$<TARGET_FILE:gui_gxml_study>" --generated "${generated}")
  set_tests_properties(gxml_compiler_contracts PROPERTIES TIMEOUT 90)
  add_test(NAME gxml_core_document_contracts COMMAND gui_gxml_core_document)
  set_tests_properties(gxml_core_document_contracts PROPERTIES TIMEOUT 60)
  add_test(NAME gxml_ir_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_gxml_ir.py"
      --executable "$<TARGET_FILE:gui_gxml_core_document>" --generated "${core_ir}")
  set_tests_properties(gxml_ir_contracts PROPERTIES TIMEOUT 90)
  add_test(NAME gxml_lsp_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_gxml_lsp.py")
  set_tests_properties(gxml_lsp_contracts PROPERTIES TIMEOUT 90)
  add_test(NAME gxml_designer_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_gxml_designer.py"
      --preview "$<TARGET_FILE:gui_gxml_designer_preview>")
  set_tests_properties(gxml_designer_contracts PROPERTIES TIMEOUT 90)
endif()

add_subdirectory(aot)
