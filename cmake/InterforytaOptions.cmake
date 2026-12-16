# Interforyta CMake option compatibility helpers.
# Safely bridges INTERFORYTA_* canonical options and legacy GUI_* options:
# - New option only: works without warnings.
# - Legacy option only: emits DEPRECATION notice and forwards to new option.
# - Both set to identical values: accepted cleanly.
# - Both set to conflicting values: fails fast with FATAL_ERROR.
# - CMake cache reuse: never overwrites user-specified cache entries with mismatched defaults.

macro(interforyta_compat_option NEW_OPT LEGACY_OPT DOC DEFAULT_VAL)
  if(DEFINED CACHE{${LEGACY_OPT}} AND DEFINED CACHE{${NEW_OPT}})
    if((${LEGACY_OPT} AND NOT ${NEW_OPT}) OR (NOT ${LEGACY_OPT} AND ${NEW_OPT}))
      message(FATAL_ERROR "Conflicting CMake options: ${NEW_OPT}=${${NEW_OPT}} and legacy ${LEGACY_OPT}=${${LEGACY_OPT}} differ.")
    endif()
  elseif(DEFINED ${LEGACY_OPT} AND DEFINED ${NEW_OPT})
    if((${LEGACY_OPT} AND NOT ${NEW_OPT}) OR (NOT ${LEGACY_OPT} AND ${NEW_OPT}))
      message(FATAL_ERROR "Conflicting CMake options: ${NEW_OPT}=${${NEW_OPT}} and legacy ${LEGACY_OPT}=${${LEGACY_OPT}} differ.")
    endif()
  elseif(DEFINED ${LEGACY_OPT} AND NOT DEFINED ${NEW_OPT})
    message(DEPRECATION "Legacy option ${LEGACY_OPT} is deprecated; use ${NEW_OPT} instead.")
    set(${NEW_OPT} "${${LEGACY_OPT}}" CACHE BOOL "${DOC}" FORCE)
  endif()
  option(${NEW_OPT} "${DOC}" "${DEFAULT_VAL}")
  # Mirror to non-cache variable so internal checks referencing either name stay consistent.
  set(${LEGACY_OPT} "${${NEW_OPT}}")
endmacro()

macro(interforyta_compat_string NEW_VAR LEGACY_VAR DOC DEFAULT_VAL)
  if(DEFINED ${LEGACY_VAR} AND DEFINED ${NEW_VAR})
    if(NOT "${${LEGACY_VAR}}" STREQUAL "${${NEW_VAR}}")
      message(FATAL_ERROR "Conflicting CMake variables: ${NEW_VAR}='${${NEW_VAR}}' and legacy ${LEGACY_VAR}='${${LEGACY_VAR}}' differ.")
    endif()
  elseif(DEFINED ${LEGACY_VAR} AND NOT DEFINED ${NEW_VAR})
    message(DEPRECATION "Legacy variable ${LEGACY_VAR} is deprecated; use ${NEW_VAR} instead.")
    set(${NEW_VAR} "${${LEGACY_VAR}}" CACHE STRING "${DOC}" FORCE)
  endif()
  if(NOT DEFINED ${NEW_VAR})
    set(${NEW_VAR} "${DEFAULT_VAL}" CACHE STRING "${DOC}")
  endif()
  set(${LEGACY_VAR} "${${NEW_VAR}}")
endmacro()

macro(interforyta_compat_path NEW_VAR LEGACY_VAR DOC DEFAULT_VAL)
  if(DEFINED ${LEGACY_VAR} AND DEFINED ${NEW_VAR})
    if(NOT "${${LEGACY_VAR}}" STREQUAL "${${NEW_VAR}}")
      message(FATAL_ERROR "Conflicting CMake paths: ${NEW_VAR}='${${NEW_VAR}}' and legacy ${LEGACY_VAR}='${${LEGACY_VAR}}' differ.")
    endif()
  elseif(DEFINED ${LEGACY_VAR} AND NOT DEFINED ${NEW_VAR})
    message(DEPRECATION "Legacy path ${LEGACY_VAR} is deprecated; use ${NEW_VAR} instead.")
    set(${NEW_VAR} "${${LEGACY_VAR}}" CACHE PATH "${DOC}" FORCE)
  endif()
  if(NOT DEFINED ${NEW_VAR})
    set(${NEW_VAR} "${DEFAULT_VAL}" CACHE PATH "${DOC}")
  endif()
  set(${LEGACY_VAR} "${${NEW_VAR}}")
endmacro()
