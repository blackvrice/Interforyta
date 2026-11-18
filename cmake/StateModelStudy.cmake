find_package(Threads REQUIRED)
foreach(probe IN ITEMS counts timing)
  set(target gui_state_model_${probe})
  add_executable(${target} "${PROJECT_SOURCE_DIR}/prototypes/state-model/main.cpp")
  target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common"
    "${PROJECT_SOURCE_DIR}/prototypes/cpp-builder")
  target_link_libraries(${target} PRIVATE GraphicsUI::Research Threads::Threads)
  if(probe STREQUAL "counts")
    target_compile_definitions(${target} PRIVATE GUI_STATE_MODEL_COUNTS)
  endif()
endforeach()

if(BUILD_TESTING)
  add_test(NAME state_model_native_contracts COMMAND "${Python3_EXECUTABLE}"
    "${PROJECT_SOURCE_DIR}/tools/verify_state_model.py"
    --counts "$<TARGET_FILE:gui_state_model_counts>" --timing "$<TARGET_FILE:gui_state_model_timing>")
  set_tests_properties(state_model_native_contracts PROPERTIES TIMEOUT 90)
endif()
