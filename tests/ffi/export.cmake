# Tests building a Basically shared library with --shared and --emit-header,
# compiling a C caller against the generated header, and verifying ABI,
# Pre contract aborts, null-pointer checks, and enum validation.
# Arguments: COMPILER, SOURCE_DIR, WORK_DIR, CC
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )

if( APPLE )
	set( lib_name "libexport_lib.dylib" )
else()
	set( lib_name "libexport_lib.so" )
endif()

# 1. Build shared library and emit C header
execute_process(
	COMMAND "${COMPILER}" --shared --emit-header=export_lib.h -O2 -o "${lib_name}" "${SOURCE_DIR}/export_lib.bas"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE out
	ERROR_VARIABLE errors
	RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "basically --shared --emit-header failed:\n${errors}" )
endif()
if( NOT EXISTS "${WORK_DIR}/${lib_name}" )
	message( FATAL_ERROR "${lib_name} was not created" )
endif()
if( NOT EXISTS "${WORK_DIR}/export_lib.h" )
	message( FATAL_ERROR "export_lib.h was not created" )
endif()

# 2. Compile C caller against generated header and link with the shared library
execute_process(
	COMMAND "${CC}" -Wall -Wextra -Werror -I "${WORK_DIR}" "${SOURCE_DIR}/export_caller.c"
	        -L "${WORK_DIR}" "-Wl,-rpath,${WORK_DIR}" -lexport_lib -lm -o "${WORK_DIR}/export_caller"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE cc_out
	ERROR_VARIABLE cc_err
	RESULT_VARIABLE cc_res )
if( NOT cc_res EQUAL 0 )
	message( FATAL_ERROR "Compiling C caller failed:\n${cc_err}" )
endif()

# 3. Run normal test suite
execute_process(
	COMMAND "${WORK_DIR}/export_caller"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE run_out
	ERROR_VARIABLE run_err
	RESULT_VARIABLE run_res )
if( NOT run_res EQUAL 0 )
	message( FATAL_ERROR "export_caller failed (${run_res}):\n${run_out}\n${run_err}" )
endif()

# 4. Run Pre contract failure test: must abort with diagnostic
execute_process(
	COMMAND "${WORK_DIR}/export_caller" pre_fail
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE pre_out
	ERROR_VARIABLE pre_err
	RESULT_VARIABLE pre_res )
if( pre_res EQUAL 0 )
	message( FATAL_ERROR "export_caller pre_fail unexpectedly succeeded" )
endif()
string( FIND "${pre_err}" "divisor must be non-zero" found_msg )
if( found_msg EQUAL -1 )
	message( FATAL_ERROR "export_caller pre_fail stderr did not contain expected diagnostic:\n${pre_err}" )
endif()

# 5. Run null pointer check test: must abort with diagnostic
execute_process(
	COMMAND "${WORK_DIR}/export_caller" null_fail
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE null_out
	ERROR_VARIABLE null_err
	RESULT_VARIABLE null_res )
if( null_res EQUAL 0 )
	message( FATAL_ERROR "export_caller null_fail unexpectedly succeeded" )
endif()
string( FIND "${null_err}" "null pointer" found_null )
if( found_null EQUAL -1 )
	message( FATAL_ERROR "export_caller null_fail stderr did not contain expected diagnostic:\n${null_err}" )
endif()

# 6. Run invalid enum value test: must abort
execute_process(
	COMMAND "${WORK_DIR}/export_caller" enum_fail
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE enum_out
	ERROR_VARIABLE enum_err
	RESULT_VARIABLE enum_res )
if( enum_res EQUAL 0 )
	message( FATAL_ERROR "export_caller enum_fail unexpectedly succeeded" )
endif()

# 6b. Run CStringView Pre( not s.is_null() ) failure test: must abort with diagnostic
execute_process(
	COMMAND "${WORK_DIR}/export_caller" cstr_null_fail
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE cstr_out
	ERROR_VARIABLE cstr_err
	RESULT_VARIABLE cstr_res )
if( cstr_res EQUAL 0 )
	message( FATAL_ERROR "export_caller cstr_null_fail unexpectedly succeeded" )
endif()
string( FIND "${cstr_err}" "s must not be null" found_cstr )
if( found_cstr EQUAL -1 )
	message( FATAL_ERROR "export_caller cstr_null_fail stderr did not contain expected diagnostic:\n${cstr_err}" )
endif()

# 6c. Run View negative count test: must abort with diagnostic
execute_process(
	COMMAND "${WORK_DIR}/export_caller" view_neg_fail
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE vneg_out
	ERROR_VARIABLE vneg_err
	RESULT_VARIABLE vneg_res )
if( vneg_res EQUAL 0 )
	message( FATAL_ERROR "export_caller view_neg_fail unexpectedly succeeded" )
endif()
string( FIND "${vneg_err}" "negative count" found_vneg )
if( found_vneg EQUAL -1 )
	message( FATAL_ERROR "export_caller view_neg_fail stderr did not contain expected diagnostic:\n${vneg_err}" )
endif()

# 7. Header-only invocation without --shared or Main must succeed
execute_process(
	COMMAND "${COMPILER}" --emit-header=header_only.h "${SOURCE_DIR}/export_lib.bas"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE ho_out
	ERROR_VARIABLE ho_err
	RESULT_VARIABLE ho_res )
if( NOT ho_res EQUAL 0 OR NOT EXISTS "${WORK_DIR}/header_only.h" )
	message( FATAL_ERROR "Header-only --emit-header failed:\n${ho_err}" )
endif()

# 8. Compile caller as C++ against generated header and run
execute_process(
	COMMAND "${CXX}" -x c++ -std=c++20 -Wall -Wextra -Werror -I "${WORK_DIR}" "${SOURCE_DIR}/export_caller.c"
	        -L "${WORK_DIR}" "-Wl,-rpath,${WORK_DIR}" -lexport_lib -lm -o "${WORK_DIR}/export_caller_cxx"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE cxx_out
	ERROR_VARIABLE cxx_err
	RESULT_VARIABLE cxx_res )
if( NOT cxx_res EQUAL 0 )
	message( FATAL_ERROR "Compiling C++ caller failed:\n${cxx_err}" )
endif()
execute_process(
	COMMAND "${WORK_DIR}/export_caller_cxx"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE cxx_run_out
	ERROR_VARIABLE cxx_run_err
	RESULT_VARIABLE cxx_run_res )
if( NOT cxx_run_res EQUAL 0 )
	message( FATAL_ERROR "export_caller_cxx failed (${cxx_run_res}):\n${cxx_run_out}\n${cxx_run_err}" )
endif()

# 9. Build static library (--static), link C caller against it, and run
execute_process(
	COMMAND "${COMPILER}" --static -O2 -o libexport_lib.a "${SOURCE_DIR}/export_lib.bas"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE st_out
	ERROR_VARIABLE st_err
	RESULT_VARIABLE st_res )
if( NOT st_res EQUAL 0 OR NOT EXISTS "${WORK_DIR}/libexport_lib.a" )
	message( FATAL_ERROR "basically --static failed:\n${st_err}" )
endif()
execute_process(
	COMMAND "${CC}" -Wall -Wextra -Werror -I "${WORK_DIR}" "${SOURCE_DIR}/export_caller.c"
	        "${WORK_DIR}/libexport_lib.a" -lm -o "${WORK_DIR}/export_caller_static"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE st_cc_out
	ERROR_VARIABLE st_cc_err
	RESULT_VARIABLE st_cc_res )
if( NOT st_cc_res EQUAL 0 )
	message( FATAL_ERROR "Linking static C caller failed:\n${st_cc_err}" )
endif()
execute_process(
	COMMAND "${WORK_DIR}/export_caller_static"
	WORKING_DIRECTORY "${WORK_DIR}"
	OUTPUT_VARIABLE st_run_out
	ERROR_VARIABLE st_run_err
	RESULT_VARIABLE st_run_res )
if( NOT st_run_res EQUAL 0 )
	message( FATAL_ERROR "export_caller_static failed (${st_run_res}):\n${st_run_out}\n${st_run_err}" )
endif()
