# The channel operations under std.channel's classes, which only standard
# libraries can use: a copy of lib with one more, tests/channels/probe.bas
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
file( COPY "${LIBRARY_DIR}/" DESTINATION "${WORK_DIR}/lib" )
file( COPY "${SOURCE_DIR}/probe.bas" DESTINATION "${WORK_DIR}/lib/std/probe" )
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
# heap.  channel_layout stores them
execute_process( COMMAND "${COMPILER}" --allow-reserved --std-dir "${WORK_DIR}/lib" --emit-llvm -O0
                         -o "${WORK_DIR}/boundaries.ll" "${SOURCE_DIR}/boundaries.bas"
                 RESULT_VARIABLE result ERROR_VARIABLE errors )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "boundaries did not compile to LLVM IR:\n${errors}" )
endif()
file( READ "${WORK_DIR}/boundaries.ll" ir )
foreach( slot "Bytes255;255;1" "Bytes256;256;1" "Bytes257;8;8" "Aligned16;16;16" "Aligned32;8;8" )
	list( GET slot 0 type )
	list( GET slot 1 size )
	list( GET slot 2 align )
	if( NOT ir MATCHES "\"__ChannelLayout\\(__Maybe\\( of ${type} \\),Int64,Int64\\)\"[^}]*store i64 ${size}, ptr %size[^}]*store i64 ${align}, ptr %align" )
		message( FATAL_ERROR "The channel of ${type} does not have slots of ${size} bytes aligned to ${align}" )
	endif()
endforeach()
