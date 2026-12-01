# The same workload must pass normally and fail specifically at invariant 1 when injected.
execute_process(
  COMMAND "${SIM}" --trace-dir "${TRACE_DIR}" --out "${OUT_DIR}/test_upgrade_race.csv"
  RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 15)
if(NOT status STREQUAL "0" OR NOT output MATCHES "RESULT: PASS upgrade_race")
  message(FATAL_ERROR "Normal upgrade race failed (${status})\n${output}\n${error}")
endif()

execute_process(
  COMMAND "${SIM}" --trace-dir "${TRACE_DIR}" --out "${OUT_DIR}/test_injected_bug.csv" --inject-bug
  RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 15)
if(NOT status STREQUAL "1" OR
   NOT error MATCHES "WARNING: --inject-bug" OR
   NOT error MATCHES "CHECKER FAILURE: Inv1: two caches hold the line in M" OR
   NOT error MATCHES "addr=0x0100" OR NOT error MATCHES "c0=M c1=M")
  message(FATAL_ERROR "Expected two Modified owners after injection (${status})\n${output}\n${error}")
endif()
message(STATUS "Injected failure detected as expected:\n${error}")
