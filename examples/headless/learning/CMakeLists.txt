cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(GraphicsUISnapshotLearning LANGUAGES CXX)
  include(CTest)
  find_package(GraphicsUI 0.1.0 EXACT CONFIG REQUIRED)
  if(TARGET GraphicsSDK::Core OR TARGET GraphicsUI::Research)
    message(FATAL_ERROR "The counter example uses only GraphicsUI::Core")
  endif()
endif()

# The installable example includes its own copies of the shared example helpers.
set(example_support "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT EXISTS "${example_support}/example.hpp")
  set(example_support "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()

add_executable(gui_core_snapshot_learning counter.cpp)
target_include_directories(gui_core_snapshot_learning PRIVATE "${example_support}")
target_link_libraries(gui_core_snapshot_learning PRIVATE GraphicsUI::Core)

if(BUILD_TESTING)
  add_test(NAME core_learning_counter_snapshot_contracts COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:gui_core_snapshot_learning>"
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/counter.txt"
    "-DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/counter-$<CONFIG>.actual.txt"
    -P "${example_support}/compare_snapshot.cmake")
  set_tests_properties(core_learning_counter_snapshot_contracts PROPERTIES TIMEOUT 60)
endif()
