# Runs one test program.  The first line of the source says what to expect:
#   ' EXPECT: exit N            compiles, and running it exits with N
#   ' EXPECT: trap              compiles, and running it stops at a precondition
#                               violation
#   ' EXPECT: error <text>      does not compile, with <text> in the error
# An optional second line, ' WARNING: <text>, expects a warning containing
# <text>.  Without it, compiling must give no warning
# Arguments: COMPILER, LLI, SOURCE, WORK_DIR
file( STRINGS "${SOURCE}" header_lines LIMIT_COUNT 2 )
list( GET header_lines 0 first_line )
set( expect_warning "" )
list( LENGTH header_lines header_count )
if( header_count GREATER 1 )
	list( GET header_lines 1 second_line )
	if( second_line MATCHES "^' WARNING: (.*)$" )
		set( expect_warning "${CMAKE_MATCH_1}" )
	endif()
endif()
if( NOT first_line MATCHES "^' EXPECT: (exit|trap|error) ?(.*)$" )
	message( FATAL_ERROR "${SOURCE} does not start with an EXPECT line" )
endif()
set( expect "${CMAKE_MATCH_1}" )
set( expect_arg "${CMAKE_MATCH_2}" )

get_filename_component( name "${SOURCE}" NAME_WE )
file( MAKE_DIRECTORY "${WORK_DIR}" )
set( ir "${WORK_DIR}/${name}.ll" )
execute_process( COMMAND "${COMPILER}" "${SOURCE}"
                 OUTPUT_FILE "${ir}"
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
	return()
endif()

if( NOT compile_result EQUAL 0 )
	message( FATAL_ERROR "Compiling failed:\n${compile_errors}" )
endif()
if( expect_warning STREQUAL "" )
	string( FIND "${compile_errors}" "Warning:" found )
	if( NOT found EQUAL -1 )
		message( FATAL_ERROR "Expected no warning, got:\n${compile_errors}" )
	endif()
else()
	string( FIND "${compile_errors}" "${expect_warning}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "Expected a warning containing '${expect_warning}', got:\n${compile_errors}" )
	endif()
endif()
# A trap kills lli with a signal.  Without this, lli spends seconds
# symbolizing a stack trace of itself
execute_process( COMMAND env LLVM_DISABLE_SYMBOLIZATION=1 "${LLI}" "${ir}"
                 RESULT_VARIABLE run_result
                 OUTPUT_QUIET ERROR_QUIET )
if( expect STREQUAL "trap" )
	if( run_result MATCHES "^[0-9]+$" )
		message( FATAL_ERROR "Expected a precondition violation, but it exited with ${run_result}" )
	endif()
elseif( NOT run_result STREQUAL expect_arg )
	message( FATAL_ERROR "Expected exit code ${expect_arg}, got ${run_result}" )
endif()
