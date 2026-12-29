# The global and thread local words: a copy of lib with
# tests/word_slots/slot_probe.bas, whose program is run compiled and by lli
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
file( COPY "${LIBRARY_DIR}/" DESTINATION "${WORK_DIR}/lib" )
file( COPY "${SOURCE_DIR}/slot_probe.bas" DESTINATION "${WORK_DIR}/lib/std" )
file( READ "${SOURCE_DIR}/main.out" expected )

function( compile )
	execute_process( COMMAND "${COMPILER}" --std-dir "${WORK_DIR}/lib" ${ARGN}
	                 RESULT_VARIABLE result ERROR_VARIABLE errors )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "basically ${ARGN} failed:\n${errors}" )
	endif()
endfunction()

function( run how )
	execute_process( COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors )
	if( NOT result EQUAL 0 OR NOT output STREQUAL expected )
		message( FATAL_ERROR "${how}: exit ${result}, output:\n${output}${errors}" )
	endif()
endfunction()

compile( -O2 -o "${WORK_DIR}/main" "${SOURCE_DIR}/main.bas" )
run( compiled "${WORK_DIR}/main" )
if( SANITIZE )
	compile( -O2 --sanitize=thread -o "${WORK_DIR}/main_tsan" "${SOURCE_DIR}/main.bas" )
	run( tsan "${CMAKE_COMMAND}" -E env DEBUGINFOD_URLS= "${WORK_DIR}/main_tsan" )
endif()
if( LLI )
	compile( --emit-llvm -o "${WORK_DIR}/main.ll" "${SOURCE_DIR}/main.bas" )
	run( lli env LLVM_DISABLE_SYMBOLIZATION=1 "${LLI}" "--dlopen=${UTF8PROC}" "--dlopen=${RUNTIME}"
	     "--extra-module=${CMAKE_CURRENT_LIST_DIR}/lli_entry.ll" --entry-function=lli_entry "${WORK_DIR}/main.ll" )
endif()

# A word cannot be used while compiling
execute_process( COMMAND "${COMPILER}" --std-dir "${WORK_DIR}/lib" -c -o "${WORK_DIR}/constant.o"
                         "${SOURCE_DIR}/constant.bas"
                 RESULT_VARIABLE result ERROR_VARIABLE errors )
string( FIND "${errors}" "cannot be worked out while compiling: it uses a global" found )
if( result EQUAL 0 OR found EQUAL -1 )
	message( FATAL_ERROR "constant.bas: exit ${result}:\n${errors}" )
endif()
