# Checks stack traces: each program prints the same, which is in program.txt,
# however it is compiled
# Arguments: COMPILER, SOURCE_DIR, WORK_DIR
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
foreach( name errors limits places )
	file( READ "${SOURCE_DIR}/${name}.txt" expected )
	foreach( flags "-O0" "-O1" "-O2" "-Os" "-O0;-g" "-O2;-g" "-O2;--no-trap-messages" )
		# From where the source is, so that its name is what the traces have
		execute_process( COMMAND "${COMPILER}" ${flags} "${name}.bas" -o "${WORK_DIR}/${name}"
		                 WORKING_DIRECTORY "${SOURCE_DIR}"
		                 ERROR_VARIABLE errors
		                 RESULT_VARIABLE result )
		# Programs that intentionally end in an uncaught throw may emit a
		# certain-violation warning under optimization, so only check exit code
		if( NOT result EQUAL 0 )
			message( FATAL_ERROR "Compiling ${name}.bas with '${flags}' failed:\n${errors}" )
		endif()
		# Both streams, in the order they are written
		execute_process( COMMAND "${WORK_DIR}/${name}" OUTPUT_VARIABLE out ERROR_VARIABLE out RESULT_VARIABLE result )
		if( NOT out STREQUAL expected )
			message( FATAL_ERROR "${name} with '${flags}' printed:\n${out}\ninstead of:\n${expected}" )
		endif()
	endforeach()
endforeach()

# Traces add no parameter to a function
file( READ "${SOURCE_DIR}/normal.bas" source )
foreach( type "std.ErrorType" "std.TracedError" )
	string( REPLACE "throw ERROR(" "throw ${type}(" this "${source}" )
	file( WRITE "${WORK_DIR}/normal.bas" "${this}" )
	execute_process( COMMAND "${COMPILER}" -O2 --emit-llvm normal.bas -o normal.ll
	                 WORKING_DIRECTORY "${WORK_DIR}" COMMAND_ERROR_IS_FATAL ANY )
	file( READ "${WORK_DIR}/normal.ll" ir )
	string( REGEX MATCH "define [^\n]*@\"Slow\\([^\n]*" header "${ir}" )
	string( REGEX REPLACE "range\\([^)]*\\) " "" clean_header "${header}" )
	string( REGEX MATCHALL "i64 %|ptr " parameters "${clean_header}" )
	if( header STREQUAL "" )
		message( FATAL_ERROR "There is no Slow in the IR" )
	endif()
	if( type STREQUAL "std.ErrorType" )
		set( expected "${parameters}" )
	elseif( NOT parameters STREQUAL expected )
		message( FATAL_ERROR "A trace changed the parameters of Slow: ${header}" )
	endif()
endforeach()
