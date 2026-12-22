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
file( WRITE "${WORK_DIR}/commands" [[
set pagination off
set debuginfod enabled off
break debugged.bas:8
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
         "Breakpoint 1, Point::Moved (self=" "debugged.bas:8"
         "$1 = 5" "$2 = 7" "$3 = 5"
         "in Main (args=" "debugged.bas:24"
         "Breakpoint 2, Total (values=" "debugged.bas:13"
         "$4 = 3" "$5 = {1, 2, 3}"
         "Line 15 of \"debugged.bas\""
         "$6 = (Char8 *) 0x"
         "\"point\""
         "x = 5, y = 7"
         "lib/prelude.bas:" "lhs = {units = {elements = " )
	string( FIND "${out}" "${expected}" found )
	if( found EQUAL -1 )
		message( FATAL_ERROR "gdb did not show '${expected}':\n${out}\n${errors}" )
	endif()
endforeach()
