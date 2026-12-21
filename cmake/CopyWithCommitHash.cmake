# Copies a build product next to itself, with the current commit in the name:
# firmware_f0587458eb.bbf
#
# Run at build time (cmake -P), so that uncommitted changes are always recognized: these builds get
# the suffix -dirty and never replace the image of the commit itself.
#
# Parameters: FILE, SOURCE_DIR, GIT_EXECUTABLE

execute_process(
  COMMAND "${GIT_EXECUTABLE}" describe --always --dirty --abbrev=10 --exclude=*
  WORKING_DIRECTORY "${SOURCE_DIR}"
  OUTPUT_VARIABLE commit
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE result
  )
if(NOT "${result}" STREQUAL "0")
  message(WARNING "Failed to get the current commit, not creating the named copy of ${FILE}")
  return()
endif()

string(REGEX REPLACE "(\\.[^./]*)$" "_${commit}\\1" named_file "${FILE}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy "${FILE}" "${named_file}" RESULT_VARIABLE result)
if(NOT "${result}" STREQUAL "0")
  message(FATAL_ERROR "Failed to create ${named_file}")
endif()
message(STATUS "Firmware image: ${named_file}")
