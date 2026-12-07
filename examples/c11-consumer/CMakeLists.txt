cmake_minimum_required(VERSION 3.25)
project(GraphicsUIC11Consumer LANGUAGES C CXX)

find_package(GraphicsUI 1.0.0 EXACT CONFIG REQUIRED)

add_executable(gui_c11_consumer main.c)
target_link_libraries(gui_c11_consumer PRIVATE GraphicsUI::Core)
set_target_properties(gui_c11_consumer PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  LINKER_LANGUAGE CXX
)
if(MSVC)
  target_compile_options(gui_c11_consumer PRIVATE $<$<COMPILE_LANGUAGE:C>:/std:c11 /utf-8 /W4 /WX>)
else()
  target_compile_options(gui_c11_consumer PRIVATE $<$<COMPILE_LANGUAGE:C>:-std=c11 -Wall -Wextra -Werror>)
endif()

enable_testing()
add_test(NAME pure_c11_gui_consumer COMMAND gui_c11_consumer)
