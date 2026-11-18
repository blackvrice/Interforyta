find_package(Threads REQUIRED)
foreach(probe IN ITEMS counts timing)
  set(target gui_lifecycle_${probe})
  add_executable(${target} "${PROJECT_SOURCE_DIR}/prototypes/lifecycle-study/main.cpp")
  target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common" "${PROJECT_SOURCE_DIR}/prototypes/cpp-builder")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research Threads::Threads)
  if(probe STREQUAL "counts")
    target_compile_definitions(${target} PRIVATE GUI_LIFECYCLE_COUNTS)
  endif()
endforeach()

if(BUILD_TESTING)
  add_test(NAME lifecycle_native_contracts COMMAND "${Python3_EXECUTABLE}"
    "${PROJECT_SOURCE_DIR}/tools/verify_lifecycle_study.py"
    --counts "$<TARGET_FILE:gui_lifecycle_counts>" --timing "$<TARGET_FILE:gui_lifecycle_timing>")
  set_tests_properties(lifecycle_native_contracts PROPERTIES TIMEOUT 90)
endif()
