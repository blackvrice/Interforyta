cmake_minimum_required(VERSION 3.25)
project(GraphicsUIExternalEntrypointsConsumer LANGUAGES CXX)

# 소스 트리 경로 참조 없이 오직 설치된 GraphicsUI::Core 패키지만 소비한다.
find_package(GraphicsUI 0.1.0 EXACT CONFIG REQUIRED)

if(TARGET GraphicsSDK::Core OR TARGET GraphicsUI::Research OR TARGET GraphicsUI::SdkRenderer)
  message(FATAL_ERROR "Installed GraphicsUI Core package leaked non-Core targets")
endif()

get_target_property(core_links GraphicsUI::Core INTERFACE_LINK_LIBRARIES)
if(core_links)
  message(FATAL_ERROR "Installed GraphicsUI::Core leaked link dependencies: ${core_links}")
endif()

enable_testing()

set(GUI_EXTERNAL_HUD_IR "" CACHE FILEPATH "Compiled .guir Data IR for consumer_game_runtime")

function(add_entrypoint_consumer name src)
  add_executable(${name} ${src})
  target_compile_features(${name} PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(${name} PRIVATE /utf-8 /W4)
  endif()
  target_link_libraries(${name} PRIVATE GraphicsUI::Core)
endfunction()

add_entrypoint_consumer(consumer_core core_entry.cpp)
add_test(NAME entrypoint_core COMMAND consumer_core)

add_entrypoint_consumer(consumer_controls controls_entry.cpp)
add_test(NAME entrypoint_controls COMMAND consumer_controls)

add_entrypoint_consumer(consumer_text text_entry.cpp)
add_test(NAME entrypoint_text COMMAND consumer_text)

add_entrypoint_consumer(consumer_designer designer_entry.cpp)
add_test(NAME entrypoint_designer COMMAND consumer_designer)

add_entrypoint_consumer(consumer_game_runtime game_runtime_entry.cpp)
if(GUI_EXTERNAL_HUD_IR)
  add_test(NAME entrypoint_game_runtime COMMAND consumer_game_runtime "${GUI_EXTERNAL_HUD_IR}")
else()
  add_test(NAME entrypoint_game_runtime COMMAND consumer_game_runtime)
endif()
