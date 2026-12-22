# Runs a program built with -g in gdb, and checks that it stops on source lines
# and shows variables, members, parameters and the calls that led there
# Arguments: COMPILER, GDB, SOURCE, WORK_DIR
file( REMOVE_RECURSE "${WORK_DIR}" )
file( MAKE_DIRECTORY "${WORK_DIR}" )
execute_process( COMMAND "${COMPILER}" -g -o "${WORK_DIR}/debugged" "${SOURCE}"
                 ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "basically -g failed:\n${errors}" )
endif()
# The debug information is in a file of its own, which gdb finds from the
# program.  -gnosplit keeps it in the program
if( NOT EXISTS "${WORK_DIR}/debugged.debug" )
	message( FATAL_ERROR "-g did not write debugged.debug" )
endif()
execute_process( COMMAND "${COMPILER}" -g -gnosplit -o "${WORK_DIR}/whole" "${SOURCE}"
                 ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 OR EXISTS "${WORK_DIR}/whole.debug" )
	message( FATAL_ERROR "-gnosplit failed, or wrote whole.debug:\n${errors}" )
endif()
file( SIZE "${WORK_DIR}/debugged" split_size )
file( SIZE "${WORK_DIR}/whole" whole_size )
if( NOT split_size LESS whole_size )
	message( FATAL_ERROR "The split program is not smaller than the whole one" )
endif()
file( WRITE "${WORK_DIR}/commands" [[
set pagination off
set debuginfod enabled off
break debugged.bas:9
break Total
run
print result.x
print self.y
print dx
bt
continue
print values.size
print values.elements[0]@values.size
next
next
info line *$pc
finish
next
print name.units.elements
print q
step
info args
]] )
execute_process( COMMAND "${GDB}" -q -batch -nx -x "${WORK_DIR}/commands" "${WORK_DIR}/debugged"
                 OUTPUT_VARIABLE out ERROR_VARIABLE errors RESULT_VARIABLE result
                 TIMEOUT 60 )
foreach( expected
         "Breakpoint 1, Point::Moved (self=" "debugged.bas:9"
         "$1 = 5" "$2 = 7" "$3 = 5"
         "in Main (args=" "debugged.bas:25"
         "Breakpoint 2, Total (values=" "debugged.bas:14"
         "$4 = 3" "$5 = {1, 2, 3}"
         "Line 16 of \"debugged.bas\""
         "$6 = (Char8 *) 0x"
         "\"point\""
         "x = 5, y = 7"
         "lib/prelude.bas:" "first = {units = {elements = " )
	string( FIND "${out}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "gdb did not show '${expected}':\n${out}\n${errors}" )
	endif()
endforeach()

# At -O2 Main is inlined into C's main, and keeps its lines
execute_process( COMMAND "${COMPILER}" -g -O2 -o "${WORK_DIR}/optimized" "${SOURCE}"
                 ERROR_VARIABLE errors RESULT_VARIABLE result )
if( NOT result EQUAL 0 )
	message( FATAL_ERROR "basically -g -O2 failed:\n${errors}" )
endif()
execute_process( COMMAND "${GDB}" -q -batch -nx -ex "set debuginfod enabled off"
                         -ex "break debugged.bas:29" -ex run -ex bt "${WORK_DIR}/optimized"
                 OUTPUT_VARIABLE out ERROR_VARIABLE errors RESULT_VARIABLE result
                 TIMEOUT 60 )
foreach( expected "Breakpoint 1, Main (args=" "debugged.bas:29" "main () at debugged.bas:21" )
	string( FIND "${out}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "gdb did not show '${expected}' at -O2:\n${out}\n${errors}" )
	endif()
endforeach()

# main is at Main's line, and making the arguments has no debug information,
# so stepping from main goes into Main rather than into the C library
execute_process( COMMAND "${GDB}" -q -batch -nx -ex "set debuginfod enabled off"
                         -ex "break main" -ex run -ex step "${WORK_DIR}/debugged"
                 OUTPUT_VARIABLE out ERROR_VARIABLE errors RESULT_VARIABLE result
                 TIMEOUT 60 )
foreach( expected "Breakpoint 1, main () at debugged.bas:21" "Main (args=" "debugged.bas:22" )
	string( FIND "${out}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "gdb did not show '${expected}' stepping from main:\n${out}\n${errors}" )
	endif()
endforeach()
