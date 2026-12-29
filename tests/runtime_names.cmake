# A function of the standard library that is exported under a basically_ name is
# what the compiler's calls of that name go to, instead of the runtime library's
file( REMOVE_RECURSE "${WORK_DIR}" )
file( COPY "${SOURCE_DIR}/lib" DESTINATION "${WORK_DIR}" )
file( READ "${SOURCE_DIR}/tests/runtime_names/override.bas" override )
file( APPEND "${WORK_DIR}/lib/std/task.bas" "${override}" )
execute_process( COMMAND "${COMPILER}" --std-dir "${WORK_DIR}/lib" -o "${WORK_DIR}/main" "${SOURCE_DIR}/tests/runtime_names/main.bas"
                 RESULT_VARIABLE result ERROR_VARIABLE errors )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "Compiling failed:\n${errors}" )
endif()
execute_process( COMMAND "${WORK_DIR}/main" RESULT_VARIABLE result OUTPUT_VARIABLE output )
if( NOT result EQUAL 0 OR NOT output STREQUAL "defined in Basically\n42\n" )
	message( FATAL_ERROR "exit ${result}, output:\n${output}" )
endif()
