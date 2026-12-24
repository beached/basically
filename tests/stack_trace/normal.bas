' A call that does not fail is the same with a trace as without one: this is
' compiled with ERROR as std.TracedError and as ErrorType
function Slow( n as Int64 ) as Int64
	if n < 0 then
		throw ERROR( "negative" )
	endif
	if n < 2 then
		return n
	endif
	return Slow( n - 1 ) + Slow( n - 2 )
endfunction

function Main( args as String[] ) as Int32
	return Slow( args.size( ) - 2 ) as Int32
endfunction
