' EXPECT: exit 0
' OUTPUT: by type:
' OUTPUT:   found here
' OUTPUT:   not found missing
' OUTPUT:   error bad key
' OUTPUT: rethrow:
' OUTPUT:   passing it on
' OUTPUT:   outer caught missing
' OUTPUT: finally:
' OUTPUT:   end returning
' OUTPUT:   finally after return
' OUTPUT:   got 5
' OUTPUT:   finally in loop 0
' OUTPUT:   finally in loop 1
' OUTPUT:   inner finally while leaving
' OUTPUT:   caught after finally
' OUTPUT: constructor:
' OUTPUT:   end member
' OUTPUT:   constructor failed
' OUTPUT: arguments:
' OUTPUT:   end argument
' OUTPUT:   caught
' OUTPUT: result:
' OUTPUT:   end result
' OUTPUT:   no result
' OUTPUT: in catch:
' OUTPUT:   first
' OUTPUT:   finally
' OUTPUT:   second
' OUTPUT: done
' OUTPUT:   end result
' Errors: catching by type, throwing again, FINALLY however a TRY is left, and
' what is destroyed as an error leaves
class Tracked
	var name = ""
	function Tracked( n as String )
		name = n
	endfunction
	function ~Tracked( )
		std.io.PrintLn( "  end " + name )
	endfunction
endclass

class Fails
	var first = Tracked( "member" )
	function Fails( reason as String )
		throw reason
	endfunction
	function ~Fails( )
		std.io.PrintLn( "  never: the object was never made" )
	endfunction
endclass

class NotFound
	var key = ""
	function NotFound( k as String )
		key = k
	endfunction
endclass

function Lookup( key as String ) as Int64
	if key = "missing" then
		throw NotFound( key )
	elseif key = "bad" then
		throw ErrorType( "bad key" )
	endif
	return 1
endfunction

' Takes its argument, so the caller builds it one
function Keep( t as Tracked, n as Int64 ) as Int64
	t.name = t.name + " kept"
	return n
endfunction

function Built( fail as Boolean ) as Tracked
	var result = Tracked( "result" )
	if fail then
		throw 1
	endif
	return result
endfunction

function Catching( key as String )
	try
		Lookup( key )
		std.io.PrintLn( "  found " + key )
	catch( e as NotFound )
		std.io.PrintLn( "  not found " + e.key )
	catch( e as ErrorType )
		std.io.PrintLn( "  error " + e.Message( ) )
	endtry
endfunction

function RethrowAll( ) as Int64
	try
		Lookup( "missing" )
	catch
		std.io.PrintLn( "  passing it on" )
		throw
	endtry
	return 0
endfunction

function FinallyOnReturn( ) as Int64
	try
		var t = Tracked( "returning" )
		return 5
	finally
		std.io.PrintLn( "  finally after return" )
	endtry
endfunction

function Main( args as String[] ) as Int32
	std.io.PrintLn( "by type:" )
	Catching( "here" )
	Catching( "missing" )
	Catching( "bad" )

	std.io.PrintLn( "rethrow:" )
	try
		RethrowAll( )
	catch( e as NotFound )
		std.io.PrintLn( "  outer caught " + e.key )
	endtry

	std.io.PrintLn( "finally:" )
	std.io.PrintLn( "  got " + FinallyOnReturn( ) as String )
	for n = 0 to 3
		try
			if n = 1 then
				break
			endif
		finally
			std.io.PrintLn( "  finally in loop " + n as String )
		endtry
	next
	try
		try
			Lookup( "bad" )
		finally
			std.io.PrintLn( "  inner finally while leaving" )
		endtry
	catch( e as ErrorType )
		std.io.PrintLn( "  caught after finally" )
	endtry

	std.io.PrintLn( "constructor:" )
	try
		var f = Fails( "constructor failed" )
	catch( e as String )
		std.io.PrintLn( "  " + e )
	endtry

	std.io.PrintLn( "arguments:" )
	try
		Keep( Tracked( "argument" ), Lookup( "missing" ) )
	catch( e as NotFound )
		std.io.PrintLn( "  caught" )
	endtry

	std.io.PrintLn( "result:" )
	try
		var r = Built( true )
	catch( e as Int64 )
		std.io.PrintLn( "  no result" )
	endtry
	var r = Built( false )

	std.io.PrintLn( "in catch:" )
	try
		try
			throw 1.5
		catch( e as Float64 )
			std.io.PrintLn( "  first" )
			throw "second"
		finally
			std.io.PrintLn( "  finally" )
		endtry
	catch( e as String )
		std.io.PrintLn( "  " + e )
	endtry
	std.io.PrintLn( "done" )
	return 0
endfunction
