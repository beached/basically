# How a standard library looks up names: a copy of lib with one more,
# tests/namespace_lookup/lookup.bas
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
file( COPY "${LIBRARY_DIR}/" DESTINATION "${WORK_DIR}/lib" )
file( COPY "${SOURCE_DIR}/lookup.bas" DESTINATION "${WORK_DIR}/lib/std/lookup" )
execute_process( COMMAND "${COMPILER}" --std-dir "${WORK_DIR}/lib" -o "${WORK_DIR}/main" "${SOURCE_DIR}/main.bas"
                 RESULT_VARIABLE result ERROR_VARIABLE errors )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "main did not compile:\n${errors}" )
endif()
file( READ "${SOURCE_DIR}/main.out" expected )
execute_process( COMMAND "${WORK_DIR}/main" RESULT_VARIABLE result OUTPUT_VARIABLE output )
if( NOT result EQUAL 0 OR NOT output STREQUAL expected )
	message( FATAL_ERROR "main: exit ${result}, output:\n${output}" )
endif()
