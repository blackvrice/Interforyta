if(NOT WIN32)
  message(FATAL_ERROR "The platform input boundary study requires Windows")
endif()

add_executable(gui_platform_input_study
  "${PROJECT_SOURCE_DIR}/prototypes/platform-input/main.cpp"
  "${PROJECT_SOURCE_DIR}/prototypes/platform-input/input.cpp"
  "${PROJECT_SOURCE_DIR}/prototypes/platform-input/automation.cpp"
  "${PROJECT_SOURCE_DIR}/prototypes/platform-input/win32.cpp")
target_link_libraries(gui_platform_input_study PRIVATE
  GraphicsUI::Research user32 imm32 ole32 oleaut32 uiautomationcore uuid)
target_include_directories(gui_platform_input_study PRIVATE "${PROJECT_SOURCE_DIR}/prototypes/common")

if(BUILD_TESTING)
  add_test(NAME platform_input_native_contracts COMMAND "${Python3_EXECUTABLE}"
    "${PROJECT_SOURCE_DIR}/tools/verify_platform_input.py" --executable "$<TARGET_FILE:gui_platform_input_study>")
  set_tests_properties(platform_input_native_contracts PROPERTIES TIMEOUT 75)
endif()
