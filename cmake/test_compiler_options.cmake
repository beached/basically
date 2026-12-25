include( CheckCXXCompilerFlag )

option( BASICALLY_USE_SANITIZERS "Enable address and undefined sanitizers" OFF )
option( DAW_WERROR "Enable WError for test builds" OFF )

function( disable_warning_if_supported warning )
	string( MAKE_C_IDENTIFIER "${warning}" warning_id )

	check_cxx_compiler_flag(
			"${warning}"
			"HAVE_${warning_id}"
			)

	if( HAVE_${warning_id} )
		string( REGEX REPLACE "^-W" "-Wno-" disabled_warning "${warning}" )
		add_compile_options( "${disabled_warning}" )
	endif()
endfunction()

disable_warning_if_supported( "-Wbitwise-instead-of-logical" )
disable_warning_if_supported( "-Wc++20-attribute-extensions" )
disable_warning_if_supported( "-Wc++20-compat" )
disable_warning_if_supported( "-Wc++20-extensions" )
disable_warning_if_supported( "-Wc++26-extensions" )
disable_warning_if_supported( "-Wc++2b-extensions" )
disable_warning_if_supported( "-Wc++2c-extensions" )
disable_warning_if_supported( "-Wc++98-compat" )
disable_warning_if_supported( "-Wc++98-compat-pedantic" )
disable_warning_if_supported( "-Wc23-extensions" )
disable_warning_if_supported( "-Wcovered-switch-default" )
disable_warning_if_supported( "-Wdocumentation" )
disable_warning_if_supported( "-Wexit-time-destructors" )
disable_warning_if_supported( "-Wfloat-equal" )
disable_warning_if_supported( "-Wgcc-compat" )
disable_warning_if_supported( "-Wglobal-constructors" )
disable_warning_if_supported( "-Wmismatched-tags" )
disable_warning_if_supported( "-Wmissing-noreturn" )
disable_warning_if_supported( "-Wmissing-prototypes" )
disable_warning_if_supported( "-Wnewline-eof" )
disable_warning_if_supported( "-Wnrvo" )
disable_warning_if_supported( "-Wnullability-extension" )
disable_warning_if_supported( "-Wpadded" )
disable_warning_if_supported( "-Wpoison-system-directories" )
disable_warning_if_supported( "-Wredundant-parens" )
disable_warning_if_supported( "-Wswitch-default" )
disable_warning_if_supported( "-Wswitch-enum" )
disable_warning_if_supported( "-Wunsafe-buffer-usage" )
disable_warning_if_supported( "-Wunused-template" )
disable_warning_if_supported( "-Wweak-vtables" )

if( ${CMAKE_CXX_COMPILER_ID} STREQUAL "Clang" AND MSVC )
	########################
	# Clang CL
	########################
	message( STATUS "Clang-CL ${CMAKE_CXX_COMPILER_VERSION} detected" )
	add_definitions( -DNOMINMAX -DD_WIN32_WINNT=0x0601 -D_CRT_SECURE_NO_WARNINGS )

	if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 19 OR ( ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 17 ))
		set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DDEBUG /permissive- /EHsc -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE" )
	else()
		set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DDEBUG /permissive- /EHsc -D_LIBCPP_ENABLE_ASSERTIONS=1" )
	endif()
	set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 -DNDEBUG /permissive- /EHsc" )
	set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /O2 -DNDEBUG /permissive- /EHsc" )
	if( DAW_WERROR )
		add_compile_options( /WX )
	endif()
	if( DAW_ALLOW_SIMD )
		message( STATUS "Using /arch:AVX2" )
		add_compile_options( /arch:AVX2 )
	endif()
elseif( ${CMAKE_CXX_COMPILER_ID} STREQUAL "Clang" OR ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" )
	# Clang and Apple Clang
	if( BASICALLY_COVERAGE )
		add_compile_options( -fprofile-instr-generate -fcoverage-mapping )
		add_link_options( -fprofile-instr-generate -fcoverage-mapping )
	endif()
	if( ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" )
		message( STATUS "Apple Clang ${CMAKE_CXX_COMPILER_VERSION} detected" )
	else()
		message( STATUS "Clang ${CMAKE_CXX_COMPILER_VERSION} detected" )
	endif()
	add_compile_options(
			-pedantic
			-Weverything
			-ftemplate-backtrace-limit=0
			-Wincompatible-pointer-types-discards-qualifiers
			)

	if( ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" )
		if( DAW_WERROR )
			add_compile_options( -Werror -pedantic-errors )
			# Cannot add trapv for testing, it breaks 128bit processing on clang/libc++
			# https://bugs.llvm.org/show_bug.cgi?id=16404
			string( FIND "$ENV{CXXFLAGS}" "-stdlib=libc++" HAS_LIBCXX )
			if( HAS_LIBCXX EQUAL -1 )
				add_compile_options( -ftrapv )
			endif()
		endif()
	else()
		if( DAW_WERROR )
			if( CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13 )
				add_compile_options( -Werror -pedantic-errors )
			endif()
			# Cannot add trapv for testing, it breaks 128bit processing on clang/libc++
			# https://bugs.llvm.org/show_bug.cgi?id=16404
			string( FIND "$ENV{CXXFLAGS}" "-stdlib=libc++" HAS_LIBCXX )
			if( HAS_LIBCXX EQUAL -1 )
				add_compile_options( -ftrapv )
			endif()
		endif()
	endif()

	if( CMAKE_SYSTEM_PROCESSOR MATCHES "(x86)|(X86)|(amd64)|(AMD64)" )
		if( NOT CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang" )
			if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 10 )
				message( STATUS "Adding Intel JCC bugfix" )
				add_compile_options( -mbranches-within-32B-boundaries )
			endif()
		endif()
	endif()
	if( DAW_ALLOW_SIMD )
		message( STATUS "Using -march=native" )
		add_compile_options( -march=native )
	endif()
	if( ${CMAKE_CXX_COMPILER_ID} STREQUAL "Clang"
			AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 9 )

		if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 19 OR ( ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 17 ))
			set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE -D_GLIBCXX_ASSERTIONS -D_FORTIFY_SOURCE=2" )
		else()
			set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG -D_LIBCPP_ENABLE_ASSERTIONS=1 -D_GLIBCXX_ASSERTIONS -D_FORTIFY_SOURCE=2" )
		endif()
		set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -g -DNDEBUG" )
		set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O3 -g -DNDEBUG" )
	else()
		if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 19 OR ( ${CMAKE_CXX_COMPILER_ID} STREQUAL "AppleClang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 17 ))
			set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE" )
		else()
			set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG -D_LIBCPP_ENABLE_ASSERTIONS=1" )
		endif()
		set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -g -DNDEBUG" )
		set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O3 -g -DNDEBUG" )
	endif()

	if( BASICALLY_USE_SANITIZERS )
		message( STATUS "Using sanitizers" )
		add_compile_options( -fsanitize=undefined,address )
		add_link_options( -fsanitize=undefined,address )
	endif()
	if( CMAKE_BUILD_TYPE STREQUAL "coverage" OR CODE_COVERAGE )
		set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -fprofile-instr-generate -fcoverage-mapping" )
		set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -fprofile-instr-generate -fcoverage-mapping" )
		set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -fprofile-instr-generate -fcoverage-mapping" )
	endif()
elseif( ${CMAKE_CXX_COMPILER_ID} STREQUAL "GNU" )
	if( BASICALLY_COVERAGE )
		add_compile_options( --coverage )
		add_link_options( --coverage )
	endif()
	message( STATUS "g++ ${CMAKE_CXX_COMPILER_VERSION} detected" )
	add_compile_options( --param max-gcse-memory=260000000
											 -Wall
											 -Wextra
											 -pedantic
											 -Wpedantic
											 -Wconversion
											 -Wduplicated-cond
											 -Wlogical-op
											 -Wold-style-cast
											 -Wshadow
											 -Wzero-as-null-pointer-constant
											 -Wnull-dereference
											 -ftemplate-backtrace-limit=0
											 )
	if( CMAKE_CXX_COMPILER_VERSION GREATER_EQUAL 12.0.0 )
		add_compile_options(
				-ffold-simple-inlines
				)
	endif()
	if( DAW_WERROR )
		add_compile_options( -Werror -pedantic-errors -ftrapv )
	endif()
	if( CMAKE_SYSTEM_PROCESSOR MATCHES "(x86)|(X86)|(amd64)|(AMD64)" )
		if( CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 9.0.0 )
			if( LINUX )
				message( STATUS "Adding Intel JCC bugfix" )
				add_compile_options( -Wa,-mbranches-within-32B-boundaries )
			endif()
		endif()
	endif()
	if( DAW_ALLOW_SIMD )
		message( STATUS "Using -march=native" )
		add_compile_options( -march=native )
	endif()

	if( BASICALLY_USE_SANITIZERS )
		message( STATUS "Using sanitizers" )
		set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG" )
		set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -g -DNDEBUG" )
		set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O3 -g -DNDEBUG" )
		add_compile_options( -fsanitize=undefined,address -fno-sanitize=null,returns-nonnull-attribute,nonnull-attribute )
		add_link_options( -fsanitize=undefined,address )
	else()
			set( CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -DDEBUG -D_GLIBCXX_ASSERTIONS" )
			set( CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -g -DNDEBUG" )
			set( CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O3 -g -DNDEBUG" )
	endif()
elseif( MSVC )
	message( STATUS "MSVC detected" )
	add_definitions( -DNOMINMAX -DD_WIN32_WINNT=0x0601 -D_SILENCE_CXX20_CISO646_REMOVED_WARNING )
	add_compile_options( "/permissive-" )
	add_compile_options( "/bigobj" )
	add_compile_options( "/wd4146" )
	add_compile_options( "/w14296" )
	add_compile_options( "/w14296" )
	add_compile_options( "/wd5240" )
	add_compile_options( "/Zc:preprocessor" )
	# Ensure that string pooling is enabled. Otherwise it breaks constexpr string literals.
	# This affects debug modes by default, but optionally Release
	# https://developercommunity.visualstudio.com/t/codegen:-constexpr-pointer-to-trailing-z/900648
	add_compile_options( "/GF" )
	if( DAW_WERROR )
		if( CMAKE_CXX_FLAGS MATCHES "/W[0-4]" )
			string( REGEX REPLACE "/W[0-4]" "/W4" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}" )
		else()
			add_compile_options( /W4 )
		endif()
		add_compile_options( /wd4127 /WX )
		add_definitions( -D_CRT_SECURE_NO_WARNINGS )
	else()
		add_compile_options( "/w14868" )
	endif()
	if( BASICALLY_USE_SANITIZERS )
		add_compile_options( /fsanitize=address )
	endif()
	if( DAW_ALLOW_SIMD )
		message( STATUS "Using /arch:AVX2" )
		add_compile_options( /arch:AVX2 )
	endif()
else()
	message( STATUS "Unknown compiler id ${CMAKE_CXX_COMPILER_ID}" )
endif()

