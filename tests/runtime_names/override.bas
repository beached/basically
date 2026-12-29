
' Added to the standard library's std.task by tests/runtime_names.cmake
export function __ProbeDetect alias "basically_deadlocks_detect" ( )
	std.io.println( "defined in Basically" )
endfunction
