# Runs one test program.  The first line of the source says what to expect:
#   ' EXPECT: exit N            compiles, and running it exits with N
#   ' EXPECT: trap              compiles, and running it stops at a precondition
#                               violation
#   ' EXPECT: error <text>      does not compile, with <text> in the error
# Optional lines after it:
#   ' WARNING: <text>           expects a warning containing <text>.  Without
#                               it, compiling must give no warning, other than
#                               that a program with trap or exit 1 always
#                               stops, or ends with an error
#   ' FLAGS: <flags>            passes <flags> to the compiler, such as
#                               --allow-reserved to test the prelude's intrinsics
#   ' MESSAGE: <text>           with trap, what the program prints to standard error
#                               has <text> in it
#   ' OUTPUT: <text>            a line the program prints.  All of them together
#                               must be all it prints
#   ' NATIVE ONLY               as the second line, does not run it with lli,
#                               e.g. as lli has signal handlers of its own
# Arguments: COMPILER, LLI, UTF8PROC, TEST_LIB (the FFI tests' C
# library, LIB "basically_test_abi"), SOURCE, WORK_DIR, and MODE: lli
# runs the IR with lli, native compiles it with -O2 into an executable and runs
# that, so the optimizer and code generation are tested too.  With native,
# SANITIZE can be address or thread
file( STRINGS "${SOURCE}" header_lines LIMIT_COUNT 3 )
list( GET header_lines 0 first_line )
set( expect_warning "" )
set( compile_flags "" )
list( LENGTH header_lines header_count )
math( EXPR last_header "${header_count} - 1" )
if( last_header GREATER 0 )
	foreach( n RANGE 1 ${last_header} )
		list( GET header_lines ${n} line )
		if( line MATCHES "^' WARNING: (.*)$" )
			set( expect_warning "${CMAKE_MATCH_1}" )
		elseif( line MATCHES "^' FLAGS: (.*)$" )
			separate_arguments( compile_flags UNIX_COMMAND "${CMAKE_MATCH_1}" )
		endif()
	endforeach()
endif()
if( NOT first_line MATCHES "^' EXPECT: (exit|trap|error) ?(.*)$" )
	message( FATAL_ERROR "${SOURCE} does not start with an EXPECT line" )
endif()
set( expect "${CMAKE_MATCH_1}" )
set( expect_arg "${CMAKE_MATCH_2}" )

get_filename_component( name "${SOURCE}" NAME_WE )
file( MAKE_DIRECTORY "${WORK_DIR}" )
if( MODE STREQUAL "native" )
	set( output "${WORK_DIR}/${name}" )
	# With debug information, so that it is checked with the optimizer too
	get_filename_component( test_lib_dir "${TEST_LIB}" DIRECTORY )
	set( mode_flags -O2 -g -L "${test_lib_dir}" -o "${output}" )
	# SANITIZE is address or thread, to run it under that sanitizer
	if( SANITIZE )
		list( APPEND mode_flags "--sanitize=${SANITIZE}" )
	endif()
else()
	set( output "${WORK_DIR}/${name}.ll" )
	set( mode_flags --emit-llvm -o "${output}" )
endif()
execute_process( COMMAND "${COMPILER}" ${compile_flags} ${mode_flags} "${SOURCE}"
                 ERROR_VARIABLE compile_errors
                 RESULT_VARIABLE compile_result )

if( expect STREQUAL "error" )
	if( compile_result EQUAL 0 )
		message( FATAL_ERROR "Expected a compile error, but it compiled" )
	endif()
	string( FIND "${compile_errors}" "${expect_arg}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "Expected an error containing '${expect_arg}', got:\n${compile_errors}" )
	endif()
	# Each ' ERROR: line is also in what was printed, such as a step of how it
	# came to be wrong
	file( STRINGS "${SOURCE}" more_errors REGEX "^' ERROR: " ENCODING UTF-8 )
	foreach( line IN LISTS more_errors )
		string( REGEX REPLACE "^' ERROR: " "" line "${line}" )
		string( FIND "${compile_errors}" "${line}" found )
		if( found EQUAL -1 )
			message( FATAL_ERROR "Expected an error containing '${line}', got:\n${compile_errors}" )
		endif()
	endforeach()
	return()
endif()

if( NOT compile_result EQUAL 0 )
	message( FATAL_ERROR "Compiling failed:\n${compile_errors}" )
endif()
if( expect_warning STREQUAL "" )
	if( expect STREQUAL "trap" OR expect_arg STREQUAL "1" )
		string( REPLACE "warning: the program always stops at a precondition violation" "" compile_errors "${compile_errors}" )
		string( REPLACE "warning: the program always ends with an error that nothing catches" "" compile_errors "${compile_errors}" )
	endif()
	string( FIND "${compile_errors}" "warning:" found )
	if( NOT found EQUAL -1 )
		message( FATAL_ERROR "Expected no warning, got:\n${compile_errors}" )
	endif()
else()
	string( FIND "${compile_errors}" "${expect_warning}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "Expected a warning containing '${expect_warning}', got:\n${compile_errors}" )
	endif()
endif()
if( MODE STREQUAL "native" )
	execute_process( COMMAND "${output}"
	                 RESULT_VARIABLE run_result
	                 OUTPUT_VARIABLE run_output
	                 ERROR_VARIABLE run_errors )
else()
	# A trap kills lli with a signal.  Without this, lli spends seconds
	# symbolizing a stack trace of itself
	# Programs that use Unicode call utf8proc
	# Detached tasks can still be running when main returns, and lli then frees
	# their code.  lli_entry.ll exits from the program instead, as a native one
	# does
	execute_process( COMMAND env LLVM_DISABLE_SYMBOLIZATION=1 "${LLI}" "--dlopen=${UTF8PROC}" "--dlopen=${TEST_LIB}"
	                         "--extra-module=${CMAKE_CURRENT_LIST_DIR}/lli_entry.ll" --entry-function=lli_entry "${output}"
	                 RESULT_VARIABLE run_result
	                 OUTPUT_VARIABLE run_output
	                 ERROR_VARIABLE run_errors )
endif()
file( STRINGS "${SOURCE}" message_lines REGEX "^' MESSAGE: " ENCODING UTF-8 )
foreach( line IN LISTS message_lines )
	string( REGEX REPLACE "^' MESSAGE: " "" line "${line}" )
	string( FIND "${run_errors}" "${line}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "Expected the message:\n${line}\ngot:\n${run_errors}" )
	endif()
endforeach()
file( STRINGS "${SOURCE}" output_lines REGEX "^' OUTPUT: " ENCODING UTF-8 )
if( output_lines )
	set( expect_output "" )
	foreach( line IN LISTS output_lines )
		string( REGEX REPLACE "^' OUTPUT: " "" line "${line}" )
		string( APPEND expect_output "${line}\n" )
	endforeach()
	if( NOT run_output STREQUAL expect_output )
		message( FATAL_ERROR "Expected the output:\n${expect_output}\ngot:\n${run_output}" )
	endif()
endif()
if( expect STREQUAL "trap" )
	if( run_result MATCHES "^[0-9]+$" )
		message( FATAL_ERROR "Expected a precondition violation, but it exited with ${run_result}" )
	endif()
elseif( NOT run_result STREQUAL expect_arg )
	message( FATAL_ERROR "Expected exit code ${expect_arg}, got ${run_result}" )
endif()
