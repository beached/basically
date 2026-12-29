# The channel intrinsics, which only standard libraries can declare, and no
# library has yet: a copy of lib with one more, tests/channels/probe.bas
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
file( COPY "${LIBRARY_DIR}/" DESTINATION "${WORK_DIR}/lib" )
file( COPY "${SOURCE_DIR}/probe.bas" DESTINATION "${WORK_DIR}/lib/std" )
foreach( program intrinsics boundaries )
	file( READ "${SOURCE_DIR}/${program}.out" expected )
	foreach( optimization -O0 -O2 )
		execute_process( COMMAND "${COMPILER}" --allow-reserved --std-dir "${WORK_DIR}/lib" ${optimization}
		                         -o "${WORK_DIR}/${program}" "${SOURCE_DIR}/${program}.bas"
		                 RESULT_VARIABLE result ERROR_VARIABLE errors )
		if( NOT result EQUAL 0 )
			message( FATAL_ERROR "${program} ${optimization} did not compile:\n${errors}" )
		endif()
		execute_process( COMMAND "${WORK_DIR}/${program}" RESULT_VARIABLE result OUTPUT_VARIABLE output )
		if( NOT result EQUAL 0 OR NOT output STREQUAL expected )
			message( FATAL_ERROR "${program} ${optimization}: exit ${result}, output:\n${output}" )
		endif()
	endforeach()
endforeach()
# The slots' size and alignment: a value's own, or a pointer's when it is on the
# heap
execute_process( COMMAND "${COMPILER}" --allow-reserved --std-dir "${WORK_DIR}/lib" --emit-llvm
                         -o "${WORK_DIR}/boundaries.ll" "${SOURCE_DIR}/boundaries.bas"
                 RESULT_VARIABLE result ERROR_VARIABLE errors )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "boundaries did not compile to LLVM IR:\n${errors}" )
endif()
file( READ "${WORK_DIR}/boundaries.ll" ir )
foreach( slot "255, i64 1" "256, i64 1" "16, i64 16" )
	if( NOT ir MATCHES "@basically_channel_new\\(i64 [^,]+, i64 ${slot}\\)" )
		message( FATAL_ERROR "No channel has slots of i64 ${slot}" )
	endif()
endforeach()
# Those of 257 bytes and of 32-byte alignment
string( REGEX MATCHALL "@basically_channel_new\\(i64 [^,]+, i64 8, i64 8\\)" boxed "${ir}" )
list( LENGTH boxed boxed_count )
if( NOT boxed_count EQUAL 2 OR ir MATCHES "@basically_channel_new\\(i64 [^,]+, i64 (257|32), " )
	message( FATAL_ERROR "Expected two channels of boxed values, found ${boxed_count}" )
endif()
