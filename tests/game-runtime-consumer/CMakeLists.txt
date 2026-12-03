cmake_minimum_required(VERSION 3.25)
project(GraphicsUIGameRuntimeConsumer LANGUAGES CXX)

# 경량 GameRuntime 배포 계약: GraphicsUI::Core만 요구하며 IDE/SDK/Research 의존성 없음
find_package(GraphicsUI 0.3.0 EXACT CONFIG REQUIRED)

if(TARGET GraphicsSDK::Core OR TARGET GraphicsUI::Research OR TARGET GraphicsUI::SdkRenderer)
  message(FATAL_ERROR "Lightweight GameRuntime Core package exposed an unrelated target")
endif()

get_target_property(core_dependencies GraphicsUI::Core INTERFACE_LINK_LIBRARIES)
if(core_dependencies)
  message(FATAL_ERROR "Unexpected Core link dependencies in GameRuntime distribution: ${core_dependencies}")
endif()

enable_testing()
add_executable(game_runtime_consumer main.cpp)
target_compile_features(game_runtime_consumer PRIVATE cxx_std_23)
if(MSVC)
  target_compile_options(game_runtime_consumer PRIVATE /utf-8 /W4)
endif()
target_link_libraries(game_runtime_consumer PRIVATE GraphicsUI::Core)

set(GUI_GAME_HUD_IR "" CACHE FILEPATH "Compiled .guir Data IR for the standalone game runtime consumer")
if(GUI_GAME_HUD_IR)
  add_test(NAME installed_game_runtime_consumer COMMAND game_runtime_consumer "${GUI_GAME_HUD_IR}")
else()
  add_test(NAME installed_game_runtime_consumer COMMAND game_runtime_consumer)
endif()
