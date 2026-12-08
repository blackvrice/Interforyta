# Both providers must build against the same supported public SDK package version (0.0.1; RHI milestone 0.5.0 via GFX_VERSION_*).
set(gui_sdk_required_version "0.0.1")

if(GUI_SDK_MODE STREQUAL "EXTERNAL")
  if(DEFINED GUI_SDK_SOURCE OR GUI_SDK_COMPATIBILITY)
    message(FATAL_ERROR "EXTERNAL GraphicsSDK mode cannot use GUI_SDK_SOURCE or GUI_SDK_COMPATIBILITY; clear the snapshot cache")
  endif()
  if(NOT TARGET GraphicsSDK::Core)
    # A standalone build (packaging) finds the installed SDK package; a parent project provides the target instead.
    find_package(GraphicsSDK ${gui_sdk_required_version} EXACT CONFIG QUIET)
  endif()
  if(NOT TARGET GraphicsSDK::Core)
    message(FATAL_ERROR "EXTERNAL GraphicsSDK mode requires an existing GraphicsSDK::Core target or an installed "
                        "GraphicsSDK ${gui_sdk_required_version} package (CMAKE_PREFIX_PATH)")
  endif()

  get_target_property(sdk_type GraphicsSDK::Core TYPE)
  if(NOT sdk_type STREQUAL "STATIC_LIBRARY")
    message(FATAL_ERROR "EXTERNAL GraphicsSDK mode requires a static GraphicsSDK::Core target")
  endif()
  if(TARGET GraphicsSDKCore)
    get_target_property(sdk_alias GraphicsSDK::Core ALIASED_TARGET)
    if(NOT sdk_alias STREQUAL "GraphicsSDKCore")
      message(FATAL_ERROR "EXTERNAL GraphicsSDK mode found a second GraphicsSDKCore target")
    endif()
  endif()
  get_target_property(sdk_imported GraphicsSDK::Core IMPORTED)
  if(sdk_imported)
    # The official installed package publishes its version through find_package.
    set(sdk_version "${GraphicsSDK_VERSION}")
  else()
    # A sibling add_subdirectory has its own project scope, not our PROJECT_VERSION.
    get_target_property(sdk_source_directory GraphicsSDK::Core SOURCE_DIR)
    get_directory_property(sdk_version DIRECTORY "${sdk_source_directory}" DEFINITION GraphicsSDK_VERSION)
  endif()
  if(NOT sdk_version STREQUAL gui_sdk_required_version)
    message(FATAL_ERROR "EXTERNAL GraphicsSDK requires version ${gui_sdk_required_version} (reported '${sdk_version}')")
  endif()

  message(STATUS "GraphicsUI uses consumer GraphicsSDK::Core (external, version ${sdk_version})")
  # Do not verify a snapshot, set SDK cache options or add a second SDK directory.
  return()
endif()

if(TARGET GraphicsSDK::Core OR TARGET GraphicsSDKCore)
  message(FATAL_ERROR "SNAPSHOT GraphicsSDK mode cannot coexist with an existing GraphicsSDK target; select EXTERNAL for the product adapter")
endif()

if(GUI_BUILD_SDK_ADAPTER)
  set(sdk_default "${PROJECT_SOURCE_DIR}/.deps/sdk-stable-verified")
else()
  set(sdk_default "${PROJECT_SOURCE_DIR}/.deps/sdk-stable")
endif()
set(GUI_SDK_SOURCE "${sdk_default}" CACHE PATH "Exported SDK source snapshot")
option(GUI_SDK_COMPATIBILITY "Explicit compatibility snapshot; never the stable pin" OFF)
if(GUI_BUILD_SDK_ADAPTER AND GUI_SDK_COMPATIBILITY)
  message(FATAL_ERROR "The product GraphicsSDK adapter requires the stable snapshot")
endif()

find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(verify_args "${PROJECT_SOURCE_DIR}/tools/verify_sdk_snapshot.py" "${GUI_SDK_SOURCE}")
if(GUI_SDK_COMPATIBILITY)
  list(APPEND verify_args --compatibility)
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" ${verify_args}
  RESULT_VARIABLE verified OUTPUT_VARIABLE verify_out ERROR_VARIABLE verify_error)
if(NOT verified STREQUAL "0")
  message(FATAL_ERROR "${verify_error}")
endif()
message(STATUS "${verify_out}")

file(GLOB_RECURSE sdk_inputs CONFIGURE_DEPENDS "${GUI_SDK_SOURCE}/include/*" "${GUI_SDK_SOURCE}/src/*" "${GUI_SDK_SOURCE}/cmake/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${sdk_inputs}
  "${GUI_SDK_SOURCE}/CMakeLists.txt" "${GUI_SDK_SOURCE}/LICENSE" "${GUI_SDK_SOURCE}/graphicsui-snapshot.json"
  "${PROJECT_SOURCE_DIR}/dependencies.lock.json" "${PROJECT_SOURCE_DIR}/tools/sdk_snapshot.py"
  "${PROJECT_SOURCE_DIR}/tools/verify_sdk_snapshot.py")
set(GFX_BUILD_TESTS OFF CACHE BOOL "SDK source is read-only dependency" FORCE)
set(GFX_BUILD_EXAMPLES OFF CACHE BOOL "No upstream example build" FORCE)
set(GFX_ENABLE_D3D12 ${WIN32} CACHE BOOL "Initial SDK backend" FORCE)
if(GUI_BUILD_SDK_PROBE OR GUI_BUILD_SDK_RENDERER_STUDY)
  set(sdk_binary_dir "${PROJECT_BINARY_DIR}/prototypes/renderer-adapter/sdk")
else()
  set(sdk_binary_dir "${PROJECT_BINARY_DIR}/_graphics_sdk")
endif()
add_subdirectory("${GUI_SDK_SOURCE}" "${sdk_binary_dir}" EXCLUDE_FROM_ALL)
