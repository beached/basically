cmake_minimum_required( VERSION 4.4 )
project( basically
				 VERSION "0.2.1"
				 DESCRIPTION "Basic Language Compiler"
				 HOMEPAGE_URL "https://github.com/beached/basically"
				 LANGUAGES C CXX
				 )

option( BASICALLY_GENERIC_X64 "Compile for generic x86-64 (-march=x86-64 -mtune=generic)" OFF )
option( BASICALLY_STATIC_LIBS "Statically link all non-C/C++-stdlib dependencies (LLVM, zlib, zstd, etc.)" OFF )
option( BASICALLY_USE_CLANG_MODULES "Use Clang implicit modules when available, falling back to PCH" ON )
option( BASICALLY_USE_PCH "Use precompiled headers when Clang modules are not used" ON )

set( BASICALLY_ARCH_FLAGS "" )
if( BASICALLY_GENERIC_X64 AND NOT MSVC )
	set( BASICALLY_ARCH_FLAGS -march=x86-64 -mtune=generic )
endif()

include( cmake/test_compiler_options.cmake )
if( BASICALLY_ARCH_FLAGS )
	add_compile_options( ${BASICALLY_ARCH_FLAGS} )
endif()
# utf8proc becomes part of programs, so it probes large
# stack frames as the programs' own functions do
set( BASICALLY_PROGRAM_C_FLAGS "" )
if( NOT MSVC )
	include( CheckCXXCompilerFlag )
	set( CMAKE_REQUIRED_FLAGS -Werror )
	check_cxx_compiler_flag( -fstack-clash-protection HAVE_STACK_CLASH_PROTECTION )
	unset( CMAKE_REQUIRED_FLAGS )
	if( HAVE_STACK_CLASH_PROTECTION )
		set( BASICALLY_PROGRAM_C_FLAGS -fstack-clash-protection )
	endif()
endif()
add_subdirectory( extern )
add_subdirectory( tests/ffi )

if( BASICALLY_STATIC_LIBS )
	set( ZLIB_USE_STATIC_LIBS ON )
endif()
find_package( LLVM CONFIG REQUIRED )
if( BASICALLY_STATIC_LIBS AND TARGET LLVMSupport AND TARGET zstd::libzstd_static )
	get_target_property( llvm_support_libs LLVMSupport INTERFACE_LINK_LIBRARIES )
	if( llvm_support_libs )
		list( TRANSFORM llvm_support_libs REPLACE "^zstd::libzstd_shared$" "zstd::libzstd_static" )
		set_target_properties( LLVMSupport PROPERTIES INTERFACE_LINK_LIBRARIES "${llvm_support_libs}" )
	endif()
endif()

list( APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}" )
# LLVM's HandleLLVMOptions relies on the pre-CMake-4.4 macro backslash
# handling (CMP0219 OLD). Scope that to the include so the rest of the project
# keeps the NEW behaviour.
cmake_policy( PUSH )
if( POLICY CMP0219 )
	cmake_policy( SET CMP0219 OLD )
endif()
include( HandleLLVMOptions )
cmake_policy( POP )
# LLVM_DEFINITIONS is a single space-separated string, not a CMake list
separate_arguments( LLVM_DEFINITIONS_LIST NATIVE_COMMAND "${LLVM_DEFINITIONS}" )
add_definitions( ${LLVM_DEFINITIONS_LIST} )

include_directories( "${CMAKE_SOURCE_DIR}/include" )

set( SOURCE_FILES
		 src/daw/basically.cpp
		 src/daw/basically/certain_violation.cpp
		 src/daw/basically/check.cpp
		 src/daw/basically/check/analysis_moves_throws.cpp
		 src/daw/basically/check/analysis_mutations.cpp
		 src/daw/basically/check/analysis_views.cpp
		 src/daw/basically/check/classes.cpp
		 src/daw/basically/check/const_eval.cpp
		 src/daw/basically/check/customize.cpp
		 src/daw/basically/check/expressions.cpp
		 src/daw/basically/check/function_values.cpp
		 src/daw/basically/check/functions.cpp
		 src/daw/basically/check/generics.cpp
		 src/daw/basically/check/methods.cpp
		 src/daw/basically/check/names_and_types.cpp
		 src/daw/basically/check/statements.cpp
		 src/daw/basically/check/when.cpp
		 src/daw/basically/check/completion.cpp
		 src/daw/basically/generate_code.cpp
		 src/daw/basically/generate_code/arrays.cpp
		 src/daw/basically/generate_code/arrays_functions.cpp
		 src/daw/basically/generate_code/arrays_methods.cpp
		 src/daw/basically/generate_code/calls_and_traps.cpp
		 src/daw/basically/generate_code/contracts.cpp
		 src/daw/basically/generate_code/errors.cpp
		 src/daw/basically/generate_code/objects.cpp
		 src/daw/basically/generate_code/types_and_abi.cpp
		 src/daw/basically/generate_code/lambdas.cpp
		 src/daw/basically/generate_code/block.cpp
		 src/daw/basically/generate_code/debug_info.cpp
		 src/daw/basically/generate_code/enums.cpp
		 src/daw/basically/generate_code/plain.cpp
		 src/daw/basically/generate_code/stack_trace.cpp
		 src/daw/basically/generate_code/expression_assignment.cpp
		 src/daw/basically/ast/pack_expansion.cpp
		 src/daw/basically/generate_code/expression_bracketed.cpp
		 src/daw/basically/generate_code/expression_convert.cpp
		 src/daw/basically/generate_code/expression_function_call.cpp
		 src/daw/basically/generate_code/expression_is_type.cpp
		 src/daw/basically/generate_code/expression_member.cpp
		 src/daw/basically/generate_code/expression_operator_call.cpp
		 src/daw/basically/generate_code/expression_value_bool.cpp
		 src/daw/basically/generate_code/expression_value_float.cpp
		 src/daw/basically/generate_code/expression_value_integer.cpp
		 src/daw/basically/generate_code/expression_value_string.cpp
		 src/daw/basically/generate_code/identifier.cpp
		 src/daw/basically/generate_code/statement_alias.cpp
		 src/daw/basically/generate_code/statement_break.cpp
		 src/daw/basically/generate_code/statement_class.cpp
		 src/daw/basically/generate_code/statement_continue.cpp
		 src/daw/basically/generate_code/statement_function_builtin.cpp
		 src/daw/basically/generate_code/foreign.cpp
		 src/daw/basically/generate_code/intrinsics.cpp
		 src/daw/basically/generate_code/statement_function_user.cpp
		 src/daw/basically/generate_code/statement_if_else_endif.cpp
		 src/daw/basically/generate_code/statement_loop_for_each.cpp
		 src/daw/basically/generate_code/statement_loop_loop_loopend.cpp
		 src/daw/basically/generate_code/statement_operator.cpp
		 src/daw/basically/generate_code/statement_return.cpp
		 src/daw/basically/generate_code/statement_switch.cpp
		 src/daw/basically/generate_code/statement_try.cpp
		 src/daw/basically/generate_code/statement_var.cpp
		 src/daw/basically/emit.cpp
		 src/daw/basically/evaluate.cpp
		 src/daw/basically/install.cpp
		 src/daw/basically/lexer.cpp
		 src/daw/basically/parser.cpp
		 src/daw/basically/parser/declarations.cpp
		 src/daw/basically/parser/expressions.cpp
		 src/daw/basically/parser/statements.cpp
		 src/daw/basically/sources.cpp
		 src/daw/basically/unicode_text.cpp
		 )

add_executable( ${PROJECT_NAME} ${SOURCE_FILES} )
target_compile_features( ${PROJECT_NAME} PRIVATE cxx_std_26 )
target_include_directories( ${PROJECT_NAME} SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS} )
# The shared libLLVM, when LLVM has one, unless static libraries are asked for
if( TARGET LLVM AND NOT BASICALLY_STATIC_LIBS )
	set( llvm_libs LLVM )
else()
	llvm_map_components_to_libnames( llvm_libs Support Core IRReader BitReader BitWriter Passes Target MC Object ObjCopy OrcJIT
	                                  AllTargetsCodeGens AllTargetsAsmParsers AllTargetsDescs
	                                  AllTargetsInfos )
endif()
# Where the files that come with the compiler are when it runs from the build
# directory.  Installed, it finds them from where it is; see install.cpp
set( BASICALLY_DEFAULT_PRELUDE_DIR "${CMAKE_SOURCE_DIR}/lib/prelude" CACHE PATH
     "The prelude of a compiler that is not installed.  The std libraries are in std beside it" )
get_filename_component( basically_prelude_dir "${BASICALLY_DEFAULT_PRELUDE_DIR}" ABSOLUTE )
file( GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/basically_build_paths.h" CONTENT
"#define BASICALLY_BUILD_UTF8PROC_DIR R\"($<TARGET_FILE_DIR:basically_utf8proc>)\"
#define BASICALLY_BUILD_STATIC_UTF8PROC R\"($<TARGET_FILE:basically_utf8proc_static>)\"
#define BASICALLY_BUILD_PRELUDE R\"(${basically_prelude_dir})\"
#define BASICALLY_BUILD_LIBRARIES R\"(${CMAKE_SOURCE_DIR}/lib/libraries)\"
" )
target_include_directories( ${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" )
target_link_libraries( ${PROJECT_NAME} PRIVATE
											 daw::daw-header-libraries
											 basically_utf8proc_static
											 ${llvm_libs}
											 )
if( CMAKE_SYSTEM_NAME STREQUAL "Linux" )
	# Drop unused transitive shared libraries from LLVM (e.g. libz3.so)
	target_link_options( ${PROJECT_NAME} PRIVATE -Wl,--as-needed )
endif()

# Prefer Clang implicit header modules when Clang, libc++ and LLVM modulemaps
# are all available; otherwise fall back to precompiled headers so every TU does
# not re-parse LLVM, STL and AST headers from scratch.
set( basically_using_clang_modules OFF )
if( BASICALLY_USE_CLANG_MODULES AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC
    AND "c++" IN_LIST CMAKE_CXX_IMPLICIT_LINK_LIBRARIES )
	set( basically_llvm_modulemap FALSE )
	foreach( llvm_inc_dir ${LLVM_INCLUDE_DIRS} )
		if( EXISTS "${llvm_inc_dir}/llvm/module.modulemap" )
			set( basically_llvm_modulemap TRUE )
			break()
		endif()
	endforeach()
	if( basically_llvm_modulemap )
		include( CheckCXXSourceCompiles )
		set( CMAKE_REQUIRED_FLAGS "-fmodules -fcxx-modules -fmodules-cache-path=${CMAKE_CURRENT_BINARY_DIR}/clang_module_cache" )
		set( CMAKE_REQUIRED_INCLUDES ${LLVM_INCLUDE_DIRS} )
		check_cxx_source_compiles( "
			#include <vector>
			#include <llvm/IR/IRBuilder.h>
			int main() { return 0; }
		" BASICALLY_HAVE_CLANG_MODULES )
		unset( CMAKE_REQUIRED_FLAGS )
		unset( CMAKE_REQUIRED_INCLUDES )
		if( BASICALLY_HAVE_CLANG_MODULES )
			set( basically_using_clang_modules ON )
			target_compile_options( ${PROJECT_NAME} PRIVATE
			                        -fmodules -fcxx-modules
			                        "-fmodules-cache-path=${CMAKE_CURRENT_BINARY_DIR}/clang_module_cache" )
			message( STATUS "Compiler header acceleration: Clang modules" )
		endif()
	endif()
endif()
if( NOT basically_using_clang_modules AND BASICALLY_USE_PCH )
	target_precompile_headers( ${PROJECT_NAME} PRIVATE
	                           <algorithm>
	                           <array>
	                           <cstdint>
	                           <format>
	                           <functional>
	                           <map>
	                           <optional>
	                           <set>
	                           <string>
	                           <string_view>
	                           <utility>
	                           <variant>
	                           <vector>
	                           <llvm/ADT/APFloat.h>
	                           <llvm/ADT/STLExtras.h>
	                           <llvm/IR/BasicBlock.h>
	                           <llvm/IR/Constants.h>
	                           <llvm/IR/DIBuilder.h>
	                           <llvm/IR/DataLayout.h>
	                           <llvm/IR/DerivedTypes.h>
	                           <llvm/IR/Function.h>
	                           <llvm/IR/IRBuilder.h>
	                           <llvm/IR/Instructions.h>
	                           <llvm/IR/Intrinsics.h>
	                           <llvm/IR/LLVMContext.h>
	                           <llvm/IR/MDBuilder.h>
	                           <llvm/IR/Module.h>
	                           <llvm/IR/Type.h>
	                           <llvm/IR/Verifier.h>
	                           <llvm/Support/raw_ostream.h>
	                           "include/daw/basically/ast.h"
	                           "include/daw/basically/check.h"
	                           )
	message( STATUS "Compiler header acceleration: precompiled headers (PCH)" )
endif()

# bin/basically and lib/basically, which can be moved together.  The compiler
# looks for the files by these names, so they are not GNUInstallDirs'
install( TARGETS ${PROJECT_NAME} RUNTIME DESTINATION bin )
install( TARGETS basically_utf8proc LIBRARY DESTINATION lib/basically )
install( FILES "$<TARGET_FILE:basically_utf8proc_static>" DESTINATION lib/basically RENAME libutf8proc.a )
install( FILES LICENSE DESTINATION lib/basically )
install( DIRECTORY lib/prelude lib/std DESTINATION lib/basically FILES_MATCHING PATTERN "*.bas" )
install( FILES readme.md LICENSE DESTINATION share/doc/basically )
install( DIRECTORY licenses DESTINATION share/doc/basically )
install( DIRECTORY doc DESTINATION share/doc/basically FILES_MATCHING PATTERN "*.md" )
install( DIRECTORY examples DESTINATION share/basically FILES_MATCHING PATTERN "*.bas" )
install( DIRECTORY tests DESTINATION share/basically )

set( CPACK_PACKAGE_NAME "${PROJECT_NAME}" )
set( CPACK_PACKAGE_VENDOR "Darrell Wright" )
set( CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}" )
set( CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}" )
set( CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE" )
set( CPACK_RESOURCE_FILE_README "${CMAKE_SOURCE_DIR}/readme.md" )
set( CPACK_STRIP_FILES OFF )
if( NOT CPACK_GENERATOR )
	set( CPACK_GENERATOR "TGZ" )
endif()
include( CPack )


# Each program in tests/programs, and in tests/libraries, whose directories are
# the libraries they import, is compiled and run with lli.  tests/programs/core
# holds those of the language and the prelude, tests/programs/std/<lib> those of
# lib/std/<lib>, and each test has its folder as a label, core or std.<lib>, for
# ctest -L.  Its first line
# says what to expect, see tests/run_program.cmake.  Those that run are also
# compiled with -O2 into executables, as native.name
enable_testing( )
# The sanitized programs are linked by clang, so their tests need it
set( basically_has_sanitizers OFF )
if( CMAKE_CXX_COMPILER_ID MATCHES "Clang" )
	set( basically_has_sanitizers ON )
endif()
find_program( LLI_EXECUTABLE lli HINTS "${LLVM_TOOLS_BINARY_DIR}" REQUIRED )
file( GLOB_RECURSE PROGRAM_TESTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tests/programs/*.bas" )
file( GLOB LIBRARY_TESTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tests/libraries/*.bas" )
list( APPEND PROGRAM_TESTS ${LIBRARY_TESTS} )
# The label of a test program: std.<lib> under tests/programs/std, else core
function( basically_test_label out_var test_source )
	if( test_source MATCHES "/tests/programs/std/([^/]+)/" )
		set( ${out_var} "std.${CMAKE_MATCH_1}" PARENT_SCOPE )
	else()
		set( ${out_var} core PARENT_SCOPE )
	endif()
endfunction()
foreach( test_source ${PROGRAM_TESTS} )
	get_filename_component( test_name "${test_source}" NAME_WE )
	file( STRINGS "${test_source}" header_lines LIMIT_COUNT 2 )
	set( native_only OFF )
	if( header_lines MATCHES "' NATIVE ONLY" )
		set( native_only ON )
	endif()
	basically_test_label( test_label "${test_source}" )
	if( NOT native_only )
		add_test( NAME program.${test_name}
		          COMMAND "${CMAKE_COMMAND}"
		                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
		                  "-DLLI=${LLI_EXECUTABLE}"
		                  "-DUTF8PROC=$<TARGET_FILE:basically_utf8proc>"
		                  "-DTEST_LIB=$<TARGET_FILE:basically_test_abi>"
		                  "-DSOURCE=${test_source}"
		                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests"
		                  -DMODE=lli
		                  -P "${CMAKE_SOURCE_DIR}/tests/run_program.cmake" )
		set_tests_properties( program.${test_name} PROPERTIES LABELS ${test_label} )
	endif()
	file( STRINGS "${test_source}" first_line LIMIT_COUNT 1 )
	if( NOT first_line MATCHES "^' EXPECT: error" )
		add_test( NAME native.${test_name}
		          COMMAND "${CMAKE_COMMAND}"
		                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
		                  "-DTEST_LIB=$<TARGET_FILE:basically_test_abi>"
		                  "-DSOURCE=${test_source}"
		                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/native"
		                  -DMODE=native
		                  -P "${CMAKE_SOURCE_DIR}/tests/run_program.cmake" )
		set_tests_properties( native.${test_name} PROPERTIES LABELS ${test_label} )
	endif()
endforeach( )

# --sanitize: what each sanitizer has to report, and that the programs that use
# tasks, channels and signals have nothing for either to report
if( basically_has_sanitizers )
	file( GLOB_RECURSE CONCURRENT_TESTS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/tests/programs/task*.bas"
	      "${CMAKE_SOURCE_DIR}/tests/programs/channel*.bas" "${CMAKE_SOURCE_DIR}/tests/programs/signal*.bas" )
	function( add_sanitizer_test test_name sanitizer test_source )
		add_test( NAME ${test_name}
		          COMMAND "${CMAKE_COMMAND}"
		                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
		                  "-DTEST_LIB=$<TARGET_FILE:basically_test_abi>"
		                  "-DSOURCE=${test_source}"
		                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/${sanitizer}"
		                  -DMODE=native
		                  "-DSANITIZE=${sanitizer}"
		                  -P "${CMAKE_SOURCE_DIR}/tests/run_program.cmake" )
		# llvm-symbolizer can crash asking a debuginfod server, and the report is
		# then lost
		basically_test_label( test_label "${test_source}" )
		set_tests_properties( ${test_name} PROPERTIES ENVIRONMENT "DEBUGINFOD_URLS=" LABELS ${test_label} )
	endfunction()
	add_sanitizer_test( asan.out_of_bounds address "${CMAKE_SOURCE_DIR}/tests/sanitize/out_of_bounds.bas" )
	add_sanitizer_test( tsan.data_race thread "${CMAKE_SOURCE_DIR}/tests/sanitize/data_race.bas" )
	add_sanitizer_test( tsan.atomic_publish thread "${CMAKE_SOURCE_DIR}/tests/sanitize/atomic_publish.bas" )
	add_sanitizer_test( asan.move_handle address "${CMAKE_SOURCE_DIR}/tests/programs/core/move_handle.bas" )
	add_sanitizer_test( asan.time_zone_files address "${CMAKE_SOURCE_DIR}/tests/programs/std/time_zone/time_zone_files.bas" )
	add_sanitizer_test( asan.published address "${CMAKE_SOURCE_DIR}/tests/programs/core/published.bas" )
	add_sanitizer_test( tsan.published thread "${CMAKE_SOURCE_DIR}/tests/programs/core/published.bas" )
	set_tests_properties( tsan.data_race tsan.atomic_publish PROPERTIES LABELS std.task )
	foreach( test_source ${CONCURRENT_TESTS} )
		get_filename_component( test_name "${test_source}" NAME_WE )
		file( STRINGS "${test_source}" first_line LIMIT_COUNT 1 )
		if( first_line MATCHES "^' EXPECT: exit" )
			add_sanitizer_test( asan.${test_name} address "${test_source}" )
			add_sanitizer_test( tsan.${test_name} thread "${test_source}" )
		endif()
	endforeach()
endif()
# The examples compile, run, and print the same with and without the optimizer
file( GLOB EXAMPLES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/examples/*.bas" )
foreach( example_source ${EXAMPLES} )
	get_filename_component( example_name "${example_source}" NAME_WE )
	set( same_as "" )
	if( example_name STREQUAL "mandelbrot_tasks" )
		set( same_as "-DSAME_AS=${CMAKE_SOURCE_DIR}/examples/mandelbrot.bas" )
	endif()
	add_test( NAME example.${example_name}
	          COMMAND "${CMAKE_COMMAND}"
	                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
	                  "-DSOURCE=${example_source}"
	                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/examples/${example_name}"
	                  ${same_as}
	                  -P "${CMAKE_SOURCE_DIR}/tests/example.cmake" )
	set_tests_properties( example.${example_name} PROPERTIES LABELS examples )
endforeach()
# Debug information, checked in gdb when it is installed
find_program( GDB_EXECUTABLE gdb )
if( GDB_EXECUTABLE )
	add_test( NAME debugger
	          COMMAND "${CMAKE_COMMAND}"
	                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
	                  "-DGDB=${GDB_EXECUTABLE}"
	                  "-DSOURCE=${CMAKE_SOURCE_DIR}/tests/debugger/debugged.bas"
	                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/debugger"
	                  -P "${CMAKE_SOURCE_DIR}/tests/debugger.cmake" )
endif()
# Exporting types and functions to C (--shared, --static and --emit-header)
add_test( NAME ffi.export
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
                  "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}/tests/ffi"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/ffi_export"
                  "-DCC=${CMAKE_C_COMPILER}"
                  "-DCXX=${CMAKE_CXX_COMPILER}"
                  -P "${CMAKE_SOURCE_DIR}/tests/ffi/export.cmake" )
# The waits for tasks and channels that the classes do not give all of, see
# tests/task_waits/waits.bas.  Built once, then run for each case
set( wait_cases main_alone task_blocked many_blocked detached_blocked queued_task_wakes queued_task_counts
     time_limit token_deadline cancelled_from_outside drop_cancels_wait inline_task_token
     channel_order channel_no_receivers channel_copied_senders channel_time_limits
     channel_cancelled channel_drop_cancels channel_many channel_large_slots
     channel_woken_receiver_cancelled channel_woken_sender_cancelled
     channel_unpublished_value channel_unfreed_slot channel_receivers_released
     channel_consumer_blocked channel_sender_blocked channels_crossed_blocked )
set( wait_builds plain )
if( basically_has_sanitizers )
	list( APPEND wait_builds tsan asan )
endif()
foreach( wait_build ${wait_builds} )
	set( wait_prefix task_waits )
	set( wait_flags "" )
	if( wait_build STREQUAL "tsan" )
		set( wait_prefix tsan.task_waits )
		set( wait_flags --sanitize=thread )
	elseif( wait_build STREQUAL "asan" )
		set( wait_prefix asan.task_waits )
		set( wait_flags --sanitize=address )
	endif()
	set( wait_program "${CMAKE_CURRENT_BINARY_DIR}/tests/task_waits/${wait_build}" )
	add_test( NAME ${wait_prefix}.build
	          COMMAND ${PROJECT_NAME} --allow-reserved -O2 ${wait_flags} -o "${wait_program}"
	                  "${CMAKE_SOURCE_DIR}/tests/task_waits/waits.bas" )
	set_tests_properties( ${wait_prefix}.build PROPERTIES FIXTURES_SETUP ${wait_prefix}
												LABELS "std.task;std.channel" )
	foreach( wait_case ${wait_cases} )
		set( deadlock OFF )
		if( wait_case MATCHES "_blocked$|^main_alone$" )
			set( deadlock ON )
		endif()
		add_test( NAME ${wait_prefix}.${wait_case}
		          COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=${wait_program}" "-DCASE=${wait_case}" "-DDEADLOCK=${deadlock}"
		                  -P "${CMAKE_SOURCE_DIR}/tests/task_waits.cmake" )
		set_tests_properties( ${wait_prefix}.${wait_case} PROPERTIES FIXTURES_REQUIRED ${wait_prefix} TIMEOUT 60
													LABELS "std.task;std.channel" )
	endforeach()
endforeach()
file( MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests/task_waits" )
# How the compiler moves values in and out of channels
add_test( NAME channels.intrinsics
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
                  "-DLIBRARY_DIR=${CMAKE_SOURCE_DIR}/lib"
                  "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}/tests/channels"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/channels"
                  -P "${CMAKE_SOURCE_DIR}/tests/channels.cmake" )
# How a standard library looks up names
add_test( NAME namespace_lookup
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
                  "-DLIBRARY_DIR=${CMAKE_SOURCE_DIR}/lib"
                  "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}/tests/namespace_lookup"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/namespace_lookup"
                  -P "${CMAKE_SOURCE_DIR}/tests/namespace_lookup.cmake" )
# The global and thread local words of the standard library
add_test( NAME word_slots
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
                  "-DLIBRARY_DIR=${CMAKE_SOURCE_DIR}/lib"
                  "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}/tests/word_slots"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/word_slots"
                  "-DLLI=${LLI_EXECUTABLE}"
                  "-DUTF8PROC=$<TARGET_FILE:basically_utf8proc>"
                  "-DSANITIZE=${basically_has_sanitizers}"
                  -P "${CMAKE_SOURCE_DIR}/tests/word_slots.cmake" )
# The compiler's output modes and targets
add_test( NAME driver
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
					"-DSOURCE=${CMAKE_SOURCE_DIR}/tests/programs/core/hello_world.bas"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/driver"
                  -P "${CMAKE_SOURCE_DIR}/tests/driver.cmake" )
# The language server, which is written in Basically.  It needs POSIX
if( NOT WIN32 )
	add_test( NAME lsp
						COMMAND "${CMAKE_COMMAND}"
						"-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
						"-DSTD_DIR=${CMAKE_SOURCE_DIR}/lib"
						"-DSOURCE=${CMAKE_SOURCE_DIR}/lsp/basically_lsp.bas"
						"-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/lsp"
						-P "${CMAKE_SOURCE_DIR}/tests/lsp.cmake" )
	# It waits a fixed time for each check, which a loaded machine can miss
	set_tests_properties( lsp PROPERTIES LABELS core RUN_SERIAL TRUE )
endif()
# Stack traces, in each way of compiling
add_test( NAME stack_trace
          COMMAND "${CMAKE_COMMAND}"
                  "-DCOMPILER=$<TARGET_FILE:${PROJECT_NAME}>"
                  "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}/tests/stack_trace"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/stack_trace"
                  -P "${CMAKE_SOURCE_DIR}/tests/stack_trace.cmake" )
# An installed compiler, after its directory is moved
add_test( NAME install
          COMMAND "${CMAKE_COMMAND}"
                  "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
                  "-DCONFIG=$<CONFIG>"
                  "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/install"
                  -P "${CMAKE_SOURCE_DIR}/tests/install.cmake" )
set_tests_properties( channels.intrinsics PROPERTIES LABELS std.channel )
set_tests_properties( ffi.export namespace_lookup word_slots driver stack_trace install PROPERTIES LABELS core )
if( GDB_EXECUTABLE )
	set_tests_properties( debugger PROPERTIES LABELS core )
endif()
# The tests' programs need utf8proc and the test library built before they run
add_dependencies( ${PROJECT_NAME} basically_utf8proc basically_utf8proc_static basically_test_abi )
