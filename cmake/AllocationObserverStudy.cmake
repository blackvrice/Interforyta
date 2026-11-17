if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The allocation observer v1 requires Windows/MSVC")
endif()
file(SHA256 "${PROJECT_SOURCE_DIR}/fixtures/allocation-observer.json" allocation_observer_sha)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/fixtures/allocation-observer.json")
add_executable(gui_allocation_observer
  "${PROJECT_SOURCE_DIR}/prototypes/common/allocation_observer.cpp"
  "${PROJECT_SOURCE_DIR}/prototypes/common/allocation_observer_main.cpp")
target_link_libraries(gui_allocation_observer PRIVATE GraphicsUI::Research)
target_compile_definitions(gui_allocation_observer PRIVATE GUI_ALLOCATION_OBSERVER_STUDY GUI_ALLOCATION_OBSERVER_SHA="${allocation_observer_sha}")
set_property(TARGET gui_allocation_observer PROPERTY INTERPROCEDURAL_OPTIMIZATION FALSE)
target_compile_options(gui_allocation_observer PRIVATE /GL- /Zc:alignedNew /Zc:sizedDealloc)
if(BUILD_TESTING)
  add_test(NAME allocation_observer_native_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/allocation_observer.py" --build "${PROJECT_BINARY_DIR}"
      --configuration "$<CONFIG>" --unique-run --output "${PROJECT_BINARY_DIR}/allocation-observer-results/$<CONFIG>")
  set_tests_properties(allocation_observer_native_contracts PROPERTIES TIMEOUT 45)
endif()
