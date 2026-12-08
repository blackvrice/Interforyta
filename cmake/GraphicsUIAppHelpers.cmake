# GraphicsUI 데스크톱 GUI 실행 파일 서브시스템 구성 헬퍼
# 기본값으로 Windows에서 콘솔 창을 숨기고(WIN32_EXECUTABLE TRUE + mainCRTStartup),
# CONSOLE 키워드 또는 GUI_SHOW_CONSOLE=ON 설정 시 콘솔 창을 표시한다.

option(GUI_SHOW_CONSOLE "Show native console window by default for GraphicsUI GUI executables" OFF)

function(graphics_ui_configure_gui_executable target)
  cmake_parse_arguments(_gui_app "CONSOLE" "" "" ${ARGN})

  if(NOT TARGET "${target}")
    message(FATAL_ERROR "graphics_ui_configure_gui_executable: target '${target}' does not exist")
  endif()

  if(WIN32)
    if(_gui_app_CONSOLE OR GUI_SHOW_CONSOLE)
      set_target_properties("${target}" PROPERTIES WIN32_EXECUTABLE FALSE)
    else()
      set_target_properties("${target}" PROPERTIES WIN32_EXECUTABLE TRUE)
      if(MSVC)
        # 표준 main(int argc, char** argv) 엔트리포인트를 유지하면서 콘솔 창을 숨긴다.
        target_link_options("${target}" PRIVATE /ENTRY:mainCRTStartup)
      endif()
    endif()
  endif()
endfunction()
