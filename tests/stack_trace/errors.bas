' The way that errors with a std.StackTrace took

class LoadError
	var line = 0
	private var trace = std.refl.stack_trace( )

	function LoadError( line as Int64 )
		self.line = line
	endfunction

	function message( ) as String
		return std.format( "bad line {}", line )
	endfunction

	function stack_trace( ) as String
		return trace as String
	endfunction
endclass

function Load( n as Int64 ) as Int64
	if n > 5 then
		throw std.TracedError( "too many" )
	endif
	if n < 0 then
		throw LoadError( n )
	endif
	return n
endfunction

' Two that call each other, so neither can be all inlined.  The calls are the
' last thing they do
function Even( n as Int64 ) as Int64
	if n = 0 then
		return Load( 9 )
	endif
	return Odd( n - 1 )
endfunction

function Odd( n as Int64 ) as Int64
	if n = 0 then
		return Load( 0 )
	endif
	return Even( n - 1 )
endfunction

function Main( args as String[] ) as Int32
	try
		std.io.println( Even( args.size( ) + 1 ) )
	catch( e as std.TracedError )
		std.io.println( "{}\n{}", e.message( ), e.stack_trace( ) )
	endtry
	' Nothing has thrown it
	var none = std.TracedError( "none" )
	std.io.println( "[{}] {}", none.stack_trace( ), std.refl.stack_trace( ).is_empty( ) )
	return Load( 0 - args.size( ) ) as Int32
endfunction
