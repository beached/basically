# Tests an installed compiler: it is installed, its directory is moved, and it
# must then use only what is in that directory
# Arguments: BUILD_DIR, CONFIG, WORK_DIR
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )

# Runs a command in WORK_DIR, which must work.  Its output is in out
function( run )
	execute_process( COMMAND ${ARGN}
	                 WORKING_DIRECTORY "${WORK_DIR}"
	                 OUTPUT_VARIABLE out
	                 ERROR_VARIABLE errors
	                 RESULT_VARIABLE result )
	if( NOT result EQUAL 0 )
		message( FATAL_ERROR "${ARGN} failed with ${result}:\n${out}\n${errors}" )
	endif()
	set( out "${out}" PARENT_SCOPE )
endfunction()

run( "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --config "${CONFIG}" --prefix "${WORK_DIR}/first" )
file( RENAME "${WORK_DIR}/first" "${WORK_DIR}/moved" )
set( compiler "${WORK_DIR}/moved/bin/basically" )

# It uses the runtime library and utf8proc, when it runs and for a constant
file( WRITE "${WORK_DIR}/program.bas" [[
const text = std.format( "é {}", 1.5 )

function Main( args as String[] ) as Int32
	std.io.println( "{} {}", text, args.size( ) as Float64 + 0.25 )
	return 0
endfunction
]] )
set( expected "é 1.5 1.25\n" )

file( CREATE_LINK "${compiler}" "${WORK_DIR}/linked" SYMBOLIC )
foreach( command "${compiler}" "${WORK_DIR}/linked" )
	foreach( option -O2 --shared-runtime )
		run( "${command}" ${option} -o program program.bas )
		run( "${WORK_DIR}/program" )
		if( NOT out STREQUAL expected )
			message( FATAL_ERROR "The program compiled with ${option} printed '${out}'" )
		endif()

		# echo shows what the linker is given
		run( "${command}" ${option} --linker=echo -o program program.bas )
		string( FIND "${out}" "${WORK_DIR}/moved/lib/basically" found )
		if( found EQUAL -1 )
			message( FATAL_ERROR "Linking with ${option} does not use the installed libraries:\n${out}" )
		endif()
		string( REPLACE "${WORK_DIR}" "" out "${out}" )
		string( FIND "${out}" "${BUILD_DIR}" found )
		if( NOT found EQUAL -1 )
			message( FATAL_ERROR "Linking with ${option} uses the build directory:\n${out}" )
		endif()
	endforeach()
endforeach()

# Debug information names the installed prelude
run( "${compiler}" -g --emit-llvm -o - program.bas )
string( FIND "${out}" "directory: \"${WORK_DIR}/moved/lib/basically/prelude\"" found )
if( found EQUAL -1 )
	message( FATAL_ERROR "The debug information does not name the installed prelude" )
endif()

# So do the libraries that come with the compiler
file( WRITE "${WORK_DIR}/counts.bas" "import std.hash_map\n\nfunction Main( args as String[] ) as Int32\n\tvar m as std.HashMap( of Int64, Int64 )\n\tm[1] = 2\n\tstd.io.println( m[1] )\n\treturn 0\nendfunction\n" )
run( "${compiler}" -g --emit-llvm -o - counts.bas )
string( REGEX MATCH "filename: \"([^\"]*)hash_map.bas\", directory: \"([^\"]*)\"" found "${out}" )
if( NOT "${CMAKE_MATCH_2}/${CMAKE_MATCH_1}" MATCHES "moved/lib/basically/std/" OR NOT EXISTS "${WORK_DIR}/moved/lib/basically/std/hash_map.bas" )
	message( FATAL_ERROR "The debug information does not name the installed std.hash_map: ${found}" )
endif()

# Installed libraries can be imported from anywhere
file( WRITE "${WORK_DIR}/moved/lib/basically/libraries/far.bas" "namespace far\n\tconst one = 1\nendnamespace\n" )
file( WRITE "${WORK_DIR}/importer.bas" "import far\n\nfunction Main( args as String[] ) as Int32\n\tstd.io.println( far.one )\n\treturn 0\nendfunction\n" )
run( "${compiler}" -o importer importer.bas )
run( "${WORK_DIR}/importer" )
if( NOT out STREQUAL "1\n" )
	message( FATAL_ERROR "The program that imports an installed library printed:\n${out}" )
endif()
