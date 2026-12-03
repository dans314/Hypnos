# Applies one patch to a downloaded dependency, once.
#   cmake -DPATCH_FILE=<file> -P ApplyPatch.cmake      (run in the dependency's source folder)
# Safe to run again: if the patch is already in place it does nothing.

execute_process(
    COMMAND git apply --reverse --check --ignore-whitespace "${PATCH_FILE}"
    RESULT_VARIABLE already_applied
    OUTPUT_QUIET ERROR_QUIET)
if(already_applied EQUAL 0)
    message(STATUS "Already applied: ${PATCH_FILE}")
    return()
endif()

execute_process(
    COMMAND git apply --ignore-whitespace "${PATCH_FILE}"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Could not apply ${PATCH_FILE}")
endif()
message(STATUS "Applied: ${PATCH_FILE}")
