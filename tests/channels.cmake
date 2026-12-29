# The channel intrinsics, which only standard libraries can declare, and no
# library has yet: a copy of lib with one more, tests/channels/probe.bas
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
file( COPY "${LIBRARY_DIR}/" DESTINATION "${WORK_DIR}/lib" )
file( COPY "${SOURCE_DIR}/probe.bas" DESTINATION "${WORK_DIR}/lib/std" )
file( READ "${SOURCE_DIR}/intrinsics.out" expected )
foreach( optimization -O0 -O2 )
	execute_process( COMMAND "${COMPILER}" --allow-reserved --std-dir "${WORK_DIR}/lib" ${optimization}
	                         -o "${WORK_DIR}/intrinsics" "${SOURCE_DIR}/intrinsics.bas"
	                 RESULT_VARIABLE result ERROR_VARIABLE errors )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "${optimization} did not compile:\n${errors}" )
	endif()
	execute_process( COMMAND "${WORK_DIR}/intrinsics" RESULT_VARIABLE result OUTPUT_VARIABLE output )
	if( NOT result EQUAL 0 OR NOT output STREQUAL expected )
		message( FATAL_ERROR "${optimization}: exit ${result}, output:\n${output}" )
	endif()
endforeach()
