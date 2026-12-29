# Runs one case of tests/task_waits/waits.bas.  A case that has to be a deadlock
# passes when one is reported and the program stops; any other when it prints ok
# and nothing else.  Arguments: PROGRAM, CASE, DEADLOCK
execute_process( COMMAND "${CMAKE_COMMAND}" -E env DEBUGINFOD_URLS= "${PROGRAM}" "${CASE}"
                 OUTPUT_VARIABLE output ERROR_VARIABLE errors RESULT_VARIABLE result )
if( DEADLOCK )
	if( result EQUAL 0 OR NOT errors MATCHES "deadlock detected" )
		message( FATAL_ERROR "No deadlock was reported, exit ${result}:\n${output}${errors}" )
	endif()
elseif( NOT result EQUAL 0 OR NOT output STREQUAL "ok\n" OR NOT errors STREQUAL "" )
	message( FATAL_ERROR "The case failed, exit ${result}:\n${output}${errors}" )
endif()
