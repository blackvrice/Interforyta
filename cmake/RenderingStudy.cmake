foreach(probe IN ITEMS counts timing)
  set(target gui_rendering_study_${probe})
  add_executable(${target}
    "${PROJECT_SOURCE_DIR}/prototypes/rendering-study/main.cpp"
    "${PROJECT_SOURCE_DIR}/prototypes/rendering-study/render.cpp")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research)
  target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common")
  if(probe STREQUAL "counts")
    target_compile_definitions(${target} PRIVATE GUI_RENDER_STUDY_COUNTS)
  endif()
endforeach()

if(BUILD_TESTING)
  add_test(NAME rendering_structure_native_contracts
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/verify_rendering_study.py"
      --counts "$<TARGET_FILE:gui_rendering_study_counts>" --timing "$<TARGET_FILE:gui_rendering_study_timing>")
  set_tests_properties(rendering_structure_native_contracts PROPERTIES TIMEOUT 90)
endif()
