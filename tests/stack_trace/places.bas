' Traces through constructors, operators, lambdas, the library, FINALLY, and an
' error that is caught and thrown again
class Mine
	var trace = std.refl.stack_trace( )
	var name = ""

	function Mine( name as String )
		self.name = name
	endfunction
endclass

class Order
	function Order( n as Int64 )
		check( n )
	endfunction

	function check( n as Int64 )
		if n > 2 then
			throw Mine( "order" )
		endif
	endfunction

	operator []( n as Int64 ) as Int64
		check( n )
		return n
	endoperator
endclass

function Show( m as Mine )
	std.io.println( "{}\n{}", m.name, m.trace )
endfunction

function Again( ) as Int64
	try
		var o = Order( 4 )
	catch( e as Mine )
		throw
	finally
		std.io.println( "finally" )
	endtry
	return 0
endfunction

function Caught( ) as Int64
	try
		return Again( )
	catch( e )
		throw
	endtry
endfunction

' What is thrown by a function that catches others is not given their places
function Other( ) as Int64
	try
		return Again( )
	catch( e as Mine )
		throw Mine( "other" )
	endtry
endfunction

function Main( args as String[] ) as Int32
	try
		var o = Order( 3 )
	catch( e as Mine )
		Show( e )
	endtry
	try
		var o = Order( 1 )
		std.io.println( o[7] )
	catch( e as Mine )
		Show( e )
	endtry
	try
		std.io.println( Caught( ) )
	catch( e as Mine )
		Show( e )
	endtry
	try
		std.io.println( Other( ) )
	catch( e as Mine )
		Show( e )
	endtry
	try
		var items = { 2, 1 }
		items.sort( function( a, b )
			if a <> b then
				throw Mine( "lambda" )
			endif
			return a < b
		endfunction )
	catch( e as Mine )
		Show( e )
	endtry
	try
		' A trace can be what is thrown
		throw std.refl.stack_trace( )
	catch( e as std.StackTrace )
		std.io.println( e )
	endtry
	return 0
endfunction
