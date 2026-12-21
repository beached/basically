# Runs one test program.  The first line of the source says what to expect:
#   ' EXPECT: exit N            compiles, and running it exits with N
#   ' EXPECT: trap              compiles, and running it stops at a precondition
#                               violation
#   ' EXPECT: error <text>      does not compile, with <text> in the error
# Arguments: COMPILER, LLI, SOURCE, WORK_DIR
file( STRINGS "${SOURCE}" first_line LIMIT_COUNT 1 )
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
execute_process( COMMAND "${LLI}" "${ir}"
                 RESULT_VARIABLE run_result
                 OUTPUT_QUIET ERROR_QUIET )
if( expect STREQUAL "trap" )
	if( run_result MATCHES "^[0-9]+$" )
		message( FATAL_ERROR "Expected a precondition violation, but it exited with ${run_result}" )
	endif()
elseif( NOT run_result STREQUAL expect_arg )
	message( FATAL_ERROR "Expected exit code ${expect_arg}, got ${run_result}" )
endif()
