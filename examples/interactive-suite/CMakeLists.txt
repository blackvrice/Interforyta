cmake_minimum_required(VERSION 3.25)
project(GraphicsUIInteractiveExamplesSuite LANGUAGES C CXX)

if(NOT TARGET GraphicsUI::Core)
  find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)
endif()

set(GUI_INTERACTIVE_EXAMPLES
  00_interactive_shell_bootstrap
  01_hello_world
  02_control_gallery
  03_theme_gallery
  04_material_effect_gallery
  05_theme_designer_demo
  06_dialog_gallery
  07_multi_window
  08_docking
  09_datagrid
  10_code_editor
  11_gxml_app
  12_cpp_app
  13_hybrid_app
  14_designer_app
  15_game_runtime_ui
  16_image_viewer
  17_data_visualization
  18_industrial_dashboard
  19_c_abi_theme_pack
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
