' EXPECT: exit 0
' OUTPUT: exact wide generic generic exact exact
' OUTPUT: array generic declared wide
' A generic parameter that matches exactly is chosen over one the argument has
' to be widened for.  A declared type that matches, or that a literal fits, is
' still chosen over a generic one
function F( of T )( _ as T ) as String where T is Int64 or T is Int32
	return "generic"
endfunction

function F( _ as Int128 ) as String
	return "wide"
endfunction

function G( of T )( _ as T ) as String
	return "generic"
endfunction

function G( _ as Int32 ) as String
	return "exact"
endfunction

function H( of T )( _ as T[] ) as String
	return "array"
endfunction

function H( _ as Int64 ) as String
	return "declared"
endfunction

function Main( ) as Int32
	readonly var small = 1i16
	readonly var middle = 2i32
	readonly var big = 3
	std.io.dumpln( " ", "exact", F( small ), F( middle ), F( big ), G( middle ), G( 5 ) )
	std.io.dumpln( " ", H( { 1 } as Int64[] ), G( big ), H( big ), F( small ) )
	return 0
endfunction
