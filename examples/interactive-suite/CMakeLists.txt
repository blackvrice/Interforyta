cmake_minimum_required(VERSION 3.25)
project(GraphicsUIInteractiveExamplesSuite LANGUAGES C CXX)

if(NOT TARGET GraphicsUI::Core)
  find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)
endif()

set(GUI_INTERACTIVE_EXAMPLES
  00_interactive_shell_bootstrap
)

enable_testing()
foreach(ex IN LISTS GUI_INTERACTIVE_EXAMPLES)
  add_executable(gui_interactive_${ex} "${ex}.cpp")
  target_link_libraries(gui_interactive_${ex} PRIVATE GraphicsUI::Core)
  target_compile_features(gui_interactive_${ex} PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(gui_interactive_${ex} PRIVATE /utf-8 /W4)
  endif()
  add_test(NAME interactive_example_${ex} COMMAND gui_interactive_${ex})
endforeach()
