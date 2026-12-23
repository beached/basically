# Compiles an example without and with the optimizer, and runs it.  It must exit
# with 0, print the same both times, and give no warning
# Arguments: COMPILER, SOURCE, WORK_DIR, and optionally SAME_AS, another example
# that prints the same
get_filename_component( name "${SOURCE}" NAME_WE )
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )

# Compiles source with level, and puts what it prints in WORK_DIR/output
function( run_example source level output )
	execute_process( COMMAND "${COMPILER}" ${level} -o "${WORK_DIR}/program" "${source}"
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL 0 OR NOT errors STREQUAL "" )
		message( FATAL_ERROR "Compiling ${source} with ${level} exited with ${result}:\n${errors}" )
	endif()
	# To a file, as the output can be binary
	execute_process( COMMAND "${WORK_DIR}/program"
	                 OUTPUT_FILE "${WORK_DIR}/${output}"
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "${source} with ${level} exited with ${result}:\n${errors}" )
	endif()
endfunction()

function( expect_same first second )
	file( SHA256 "${WORK_DIR}/${first}" first_hash )
	file( SHA256 "${WORK_DIR}/${second}" second_hash )
	if( NOT first_hash STREQUAL second_hash )
		message( FATAL_ERROR "${name}: ${first} and ${second} in ${WORK_DIR} are not the same" )
	endif()
endfunction()

run_example( "${SOURCE}" -O0 O0.out )
run_example( "${SOURCE}" -O2 O2.out )
expect_same( O0.out O2.out )
if( SAME_AS )
	run_example( "${SAME_AS}" -O2 other.out )
	expect_same( O2.out other.out )
endif()
