function(gui_component_fixture target)
  set(generated "${PROJECT_BINARY_DIR}/components-generated")
  set(header "${generated}/runtime_components_fixture.hpp")
  if(NOT TARGET gui_component_assets)
    find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
    add_custom_command(OUTPUT "${header}"
      COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/runtime_components.py"
        --protocol "${PROJECT_SOURCE_DIR}/fixtures/runtime-components.json" --emit-header --output "${header}"
      DEPENDS "${PROJECT_SOURCE_DIR}/tools/runtime_components.py" "${PROJECT_SOURCE_DIR}/fixtures/runtime-components.json"
      VERBATIM)
    add_custom_target(gui_component_assets DEPENDS "${header}")
  endif()
  add_dependencies(${target} gui_component_assets)
  target_include_directories(${target} PRIVATE "${generated}")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research)
endfunction()
