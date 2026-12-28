# Copyright (c) Darrell Wright
#
# Distributed under the Boost Software License, Version 1.0. (See accompanying
# file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
#
# Official repository: https://github.com/beached/basically
#

include( FetchContent )

set( DAW_ENABLE_TESTING OFF )

find_package( daw-header-libraries CONFIG QUIET )
if( NOT TARGET daw::daw-header-libraries )
	FetchContent_Declare(
		header_libraries
		GIT_REPOSITORY https://github.com/beached/header_libraries.git
		GIT_TAG v2
		# Its headers are not installed with the compiler
		EXCLUDE_FROM_ALL
	)

	FetchContent_MakeAvailable( header_libraries )
endif()

# utf8proc gives the prelude Unicode's rules: graphemes, normalization and
# UTF-8.  Compiled programs call it, and the compiler does for names.  Both are linked
# with the static library.  The shared one is for what loads it instead: lli in
# the tests, working out constants, and --shared-runtime.  Its own
# CMakeLists.txt is not used; SOURCE_SUBDIR names a folder it does not have
FetchContent_Declare(
        utf8proc
        GIT_REPOSITORY https://github.com/JuliaStrings/utf8proc.git
        GIT_TAG v2.12.0
        SOURCE_SUBDIR not-used
)
FetchContent_MakeAvailable( utf8proc )
# Its license asks for this with every copy
install( FILES "${utf8proc_SOURCE_DIR}/LICENSE.md" DESTINATION lib/basically RENAME utf8proc-LICENSE.md )
add_library( basically_utf8proc SHARED "${utf8proc_SOURCE_DIR}/utf8proc.c" )
set_target_properties( basically_utf8proc PROPERTIES OUTPUT_NAME utf8proc C_VISIBILITY_PRESET hidden )
target_compile_definitions( basically_utf8proc PRIVATE UTF8PROC_EXPORTS )
# It is third party C, so the project's C++ warning options do not apply.  It
# becomes part of programs, so it is optimized even when the compiler is not
set_property( TARGET basically_utf8proc PROPERTY COMPILE_OPTIONS -O2 ${BASICALLY_ARCH_FLAGS} ${BASICALLY_PROGRAM_C_FLAGS} )
target_include_directories( basically_utf8proc PUBLIC "${utf8proc_SOURCE_DIR}" )

# UTF8PROC_STATIC and hidden keep a program from exporting it to the shared
# libraries it uses, which can have a utf8proc of their own
add_library( basically_utf8proc_static STATIC "${utf8proc_SOURCE_DIR}/utf8proc.c" )
set_target_properties( basically_utf8proc_static PROPERTIES C_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON )
target_compile_definitions( basically_utf8proc_static PUBLIC UTF8PROC_STATIC )
target_include_directories( basically_utf8proc_static SYSTEM PUBLIC "${utf8proc_SOURCE_DIR}" )
set_property( TARGET basically_utf8proc_static PROPERTY COMPILE_OPTIONS -O2 ${BASICALLY_ARCH_FLAGS} ${BASICALLY_PROGRAM_C_FLAGS} -ffunction-sections -fdata-sections )
