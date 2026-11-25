cmake_minimum_required(VERSION 3.25)
project(GraphicsUITextPipelineProbe LANGUAGES C CXX)

set(GUI_FREETYPE_SOURCE "" CACHE PATH "Local pinned FreeType checkout")
find_package(Git REQUIRED)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies.lock.json" dependencies)
string(JSON expected_revision GET "${dependencies}" freetype commit)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${GUI_FREETYPE_SOURCE}" rev-parse HEAD
  RESULT_VARIABLE revision_result OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${GUI_FREETYPE_SOURCE}" diff --quiet HEAD --
  RESULT_VARIABLE source_diff)
if(NOT revision_result EQUAL 0 OR NOT source_diff EQUAL 0 OR NOT revision STREQUAL expected_revision)
  message(FATAL_ERROR "Pass the clean pinned FreeType source using GUI_FREETYPE_SOURCE")
endif()

foreach(dependency IN ITEMS HARFBUZZ PNG ZLIB BZIP2 BROTLI)
  set(FT_DISABLE_${dependency} ON CACHE BOOL "Disable optional dependency for the isolated probe" FORCE)
endforeach()
set(BUILD_SHARED_LIBS OFF)
add_subdirectory("${GUI_FREETYPE_SOURCE}" freetype EXCLUDE_FROM_ALL)
add_executable(gui_freetype_probe freetype_probe.cpp)
target_compile_features(gui_freetype_probe PRIVATE cxx_std_23)
target_link_libraries(gui_freetype_probe PRIVATE freetype)
