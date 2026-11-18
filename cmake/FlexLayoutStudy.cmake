if(NOT WIN32)
  message(FATAL_ERROR "The Flex layout study requires Windows DirectWrite")
endif()

foreach(probe IN ITEMS counts timing)
  set(target gui_flex_layout_${probe})
  add_executable(${target}
    "${PROJECT_SOURCE_DIR}/prototypes/flex-layout/main.cpp"
    "${PROJECT_SOURCE_DIR}/prototypes/flex-layout/layout.cpp"
    "${PROJECT_SOURCE_DIR}/prototypes/flex-layout/directwrite.cpp")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research dwrite)
  target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common")
  if(probe STREQUAL "counts")
    target_compile_definitions(${target} PRIVATE GUI_FLEX_COUNTS)
  endif()
endforeach()
if(BUILD_TESTING)
  add_test(NAME flex_layout_native_contracts COMMAND "${Python3_EXECUTABLE}"
    "${PROJECT_SOURCE_DIR}/tools/verify_flex_layout.py"
    --counts "$<TARGET_FILE:gui_flex_layout_counts>" --timing "$<TARGET_FILE:gui_flex_layout_timing>")
  set_tests_properties(flex_layout_native_contracts PROPERTIES TIMEOUT 90)
endif()
