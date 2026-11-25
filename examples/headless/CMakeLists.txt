cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(GraphicsUIHeadlessExamples LANGUAGES CXX)
  include(CTest)
  find_package(GraphicsUI 0.0.1 EXACT CONFIG REQUIRED)
  if(TARGET GraphicsSDK::Core OR TARGET GraphicsUI::Research)
    message(FATAL_ERROR "The installed example project requires only GraphicsUI::Core")
  endif()
endif()

foreach(example IN ITEMS hello_world settings)
  set(target gui_core_${example})
  add_executable(${target} ${example}.cpp)
  target_link_libraries(${target} PRIVATE GraphicsUI::Core)
  if(MSVC AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    target_compile_options(${target} PRIVATE /utf-8)
  endif()
  if(BUILD_TESTING)
    add_test(NAME core_${example}_snapshot_contracts COMMAND "${CMAKE_COMMAND}"
      "-DPROGRAM=$<TARGET_FILE:${target}>"
      "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/snapshots/${example}.txt"
      "-DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/${example}-$<CONFIG>.actual.txt"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/compare_snapshot.cmake")
  endif()
endforeach()

add_executable(gui_core_virtual_list virtual_list.cpp)
target_link_libraries(gui_core_virtual_list PRIVATE GraphicsUI::Core)
add_executable(gui_core_data_views data_views.cpp)
target_link_libraries(gui_core_data_views PRIVATE GraphicsUI::Core)
add_executable(gui_core_visual_effects visual_effects.cpp)
target_link_libraries(gui_core_visual_effects PRIVATE GraphicsUI::Core)

if(BUILD_TESTING)
  add_test(NAME core_example_lifetime_contracts COMMAND gui_core_settings --verify-lifetimes)
  add_test(NAME core_settings_style_contracts COMMAND gui_core_settings --verify-style)
  add_test(NAME core_settings_value_contracts COMMAND gui_core_settings --verify-values)
  add_test(NAME core_virtual_list_contracts COMMAND gui_core_virtual_list)
  add_test(NAME core_data_view_scale_contracts COMMAND gui_core_data_views)
  add_test(NAME core_visual_effects_contracts COMMAND gui_core_visual_effects)
  set_tests_properties(core_hello_world_snapshot_contracts core_settings_snapshot_contracts
    core_example_lifetime_contracts core_settings_style_contracts core_settings_value_contracts
    core_virtual_list_contracts core_data_view_scale_contracts core_visual_effects_contracts PROPERTIES TIMEOUT 60)
endif()
