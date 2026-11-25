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
  DEPENDS gui_dsl_codegen "${compiler}" "${PROJECT_SOURCE_DIR}/tools/gxml_schema.py" "${markup}" "${style}"
  VERBATIM)
add_custom_target(gui_gxml_sources DEPENDS "${stamp}")

add_executable(gui_gxml_study main.cpp)
# Keep the generated header tracked even when Ninja cannot decode localized MSVC include notices.
set_property(SOURCE main.cpp APPEND PROPERTY OBJECT_DEPENDS "${header}")
target_include_directories(gui_gxml_study PRIVATE "${generated}")
target_link_libraries(gui_gxml_study PRIVATE gui_declarative_dsl)
add_dependencies(gui_gxml_study gui_gxml_sources)

if(BUILD_TESTING)
  add_test(NAME gxml_compiler_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/test_gxml_compiler.py"
      --codegen "$<TARGET_FILE:gui_dsl_codegen>" --executable "$<TARGET_FILE:gui_gxml_study>" --generated "${generated}")
  set_tests_properties(gxml_compiler_contracts PROPERTIES TIMEOUT 90)
endif()
