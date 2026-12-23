' How many calls a trace keeps
const none = 0

class Mine
	var trace = std.refl.stack_trace( 2 )
endclass

function Load( calls as Int64 ) as Int64
	if calls = 0 then
		throw std.TracedError( "none", 3, none )
	elseif calls = 1 then
		throw std.TracedError( "one", 3, 1 )
	elseif calls = 2 then
		throw Mine( )
	elseif calls = 9 then
		throw std.TracedError( "default" )
	endif
	throw std.TracedError( "run time", 3, calls )
endfunction

function Middle( calls as Int64 ) as Int64
	return Load( calls )
endfunction

function Main( args as String[] ) as Int32
	foreach n in { 0, 1, 2, 3, 9 }
		try
			std.io.println( Middle( n ) )
		catch( e as std.TracedError )
			std.io.println( "{}\n{}", e.message( ), e.stack_trace( ) )
		catch( e as Mine )
			std.io.println( "mine {}\n{}", e.trace.size( ), e.trace )
		endtry
	next
	return Load( 0 ) as Int32
endfunction
