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
		Print( "  end " + name )
	endfunction
endclass

class Fails
	var first = Tracked( "member" )
	function Fails( reason as String )
		throw reason
	endfunction
	function ~Fails( )
		Print( "  never: the object was never made" )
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
		Print( "  found " + key )
	catch( e as NotFound )
		Print( "  not found " + e.key )
	catch( e as ErrorType )
		Print( "  error " + e.Message( ) )
	endtry
endfunction

function RethrowAll( ) as Int64
	try
		Lookup( "missing" )
	catch
		Print( "  passing it on" )
		throw
	endtry
	return 0
endfunction

function FinallyOnReturn( ) as Int64
	try
		var t = Tracked( "returning" )
		return 5
	finally
		Print( "  finally after return" )
	endtry
endfunction

function Main( args as String[] ) as Int32
	Print( "by type:" )
	Catching( "here" )
	Catching( "missing" )
	Catching( "bad" )

	Print( "rethrow:" )
	try
		RethrowAll( )
	catch( e as NotFound )
		Print( "  outer caught " + e.key )
	endtry

	Print( "finally:" )
	Print( "  got " + FinallyOnReturn( ) as String )
	for n = 0 to 3
		try
			if n = 1 then
				break
			endif
		finally
			Print( "  finally in loop " + n as String )
		endtry
	next
	try
		try
			Lookup( "bad" )
		finally
			Print( "  inner finally while leaving" )
		endtry
	catch( e as ErrorType )
		Print( "  caught after finally" )
	endtry

	Print( "constructor:" )
	try
		var f = Fails( "constructor failed" )
	catch( e as String )
		Print( "  " + e )
	endtry

	Print( "arguments:" )
	try
		Keep( Tracked( "argument" ), Lookup( "missing" ) )
	catch( e as NotFound )
		Print( "  caught" )
	endtry

	Print( "result:" )
	try
		var r = Built( true )
	catch( e as Int64 )
		Print( "  no result" )
	endtry
	var r = Built( false )

	Print( "in catch:" )
	try
		try
			throw 1.5
		catch( e as Float64 )
			Print( "  first" )
			throw "second"
		finally
			Print( "  finally" )
		endtry
	catch( e as String )
		Print( "  " + e )
	endtry
	Print( "done" )
	return 0
endfunction
