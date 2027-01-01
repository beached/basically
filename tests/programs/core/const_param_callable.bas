' EXPECT: exit 0
' OUTPUT: 3 2 6
' OUTPUT: 3 2 6
' A function that calls its parameter is made again for each CONST argument
class Holder
	var call = 0

	operator ()( x as Int64 ) as Int64
		return x * 3
	endoperator
endclass

function typed( of F )( f as F, x as Int64, again as Boolean const ) as Int64
	if again then
		return f( f( x ) )
	endif
	return f( x )
endfunction

function untyped( f, x as Int64, again as Boolean const ) as Int64
	if again then
		return ( f )( f( x ) )
	endif
	return ( f )( x )
endfunction

function Main( ) as Int32
	var add = function( x as Int64 ) x + 1
	std.io.dumpln( " ", typed( add, 1, true ), typed( add, 1, false ), typed( Holder( ), 2, false ) )
	std.io.dumpln( " ", untyped( add, 1, true ), untyped( add, 1, false ), untyped( Holder( ), 2, false ) )
	return 0
endfunction
