# For memory mapped files.  Included as SYSTEM, so that its headers' warnings are not errors here
set( basically_header_libraries
     "$<TARGET_PROPERTY:daw::daw-header-libraries,INTERFACE_INCLUDE_DIRECTORIES>" )

# The runtime library: what compiled programs need that is easier to get from
# C++ than to write in Basically.  The prelude calls it with LIB "basically_runtime".
# Compiled programs use it, the compiler does not.  Programs are linked with the
# static library.  The shared one is for what loads it instead: lli in the
# tests, working out constants, and --shared-runtime.  They become part of
# programs, so they are optimized even when the compiler is not
add_library( basically_runtime SHARED basically_tasks.cpp basically_time_zone.cpp basically_leap_seconds.cpp basically_signals.cpp )
find_package( Threads REQUIRED )
target_link_libraries( basically_runtime PRIVATE Threads::Threads )
target_include_directories( basically_runtime SYSTEM PRIVATE "${basically_header_libraries}" )
target_compile_features( basically_runtime PRIVATE cxx_std_20 )
set_target_properties( basically_runtime PROPERTIES CXX_VISIBILITY_PRESET hidden )
# The project's options, such as sanitizers, would make it need their runtimes
# in every program that loads it
set_property( TARGET basically_runtime PROPERTY COMPILE_OPTIONS -O2 ${BASICALLY_ARCH_FLAGS} ${BASICALLY_PROGRAM_C_FLAGS} -Wall -Wextra -Werror )
set_property( TARGET basically_runtime PROPERTY LINK_OPTIONS "" )
# Its threads can still be running when what loaded it, such as lli, unloads it
# while exiting
if( CMAKE_SYSTEM_NAME STREQUAL "Linux" )
	set_property( TARGET basically_runtime APPEND PROPERTY LINK_OPTIONS "LINKER:-z,nodelete" )
endif()

add_library( basically_runtime_static STATIC basically_tasks.cpp basically_time_zone.cpp basically_leap_seconds.cpp basically_signals.cpp )
target_include_directories( basically_runtime_static SYSTEM PRIVATE "${basically_header_libraries}" )
target_compile_features( basically_runtime_static PRIVATE cxx_std_20 )
set_target_properties( basically_runtime_static PROPERTIES CXX_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON )
set_property( TARGET basically_runtime_static PROPERTY COMPILE_OPTIONS -O2 ${BASICALLY_ARCH_FLAGS} ${BASICALLY_PROGRAM_C_FLAGS} -Wall -Wextra -Werror -ffunction-sections -fdata-sections )

# For --sanitize.  ThreadSanitizer cannot see the atomics of code that it has
# not instrumented, and so reports races that are not there.  Built with clang
# only, as the programs are instrumented by LLVM and linked by clang
if( CMAKE_CXX_COMPILER_ID MATCHES "Clang" )
	foreach( sanitizer asan tsan )
		set( sanitize_flag -fsanitize=address )
		if( sanitizer STREQUAL "tsan" )
			set( sanitize_flag -fsanitize=thread )
		endif()
		set( target basically_runtime_${sanitizer} )
		add_library( ${target} STATIC basically_tasks.cpp basically_time_zone.cpp basically_leap_seconds.cpp basically_signals.cpp )
		target_include_directories( ${target} SYSTEM PRIVATE "${basically_header_libraries}" )
		target_compile_features( ${target} PRIVATE cxx_std_20 )
		set_target_properties( ${target} PROPERTIES CXX_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON )
		set_property( TARGET ${target} PROPERTY COMPILE_OPTIONS -O1 -g -fno-omit-frame-pointer ${sanitize_flag} ${BASICALLY_ARCH_FLAGS} -Wall -Wextra -Werror )
	endforeach()
endif()
