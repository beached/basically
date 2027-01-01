' EXPECT: exit 0
' OUTPUT: by type:
' OUTPUT:   caught big 1 4095
' OUTPUT:   end big 1
' OUTPUT: rethrow:
' OUTPUT:   passing on big 2
' OUTPUT:   outer caught big 2
' OUTPUT:   end big 2
' OUTPUT: anything:
' OUTPUT:   is big 3
' OUTPUT:   case big 3
' OUTPUT:   end big 3
' OUTPUT: moved out:
' OUTPUT:   kept big 4
' OUTPUT:   end big 4
' OUTPUT:   end big 4
' OUTPUT: constructor:
' OUTPUT:   end part
' OUTPUT:   constructor failed
' OUTPUT: finally:
' OUTPUT:   inner caught small
' OUTPUT:   inner caught big 6
' OUTPUT:   end big 6
' OUTPUT:   outer caught big 5
' OUTPUT:   end big 5
' OUTPUT: mixed:
' OUTPUT:   inner passes on big 7
' OUTPUT:   outer caught big 7
' OUTPUT:   end big 7
' OUTPUT:   small here
' OUTPUT: shared:
' OUTPUT:   caught medium 29
' OUTPUT:   passed on small
' OUTPUT:   changed medium 30
' OUTPUT:   again medium 29
' OUTPUT: recursion: 500500
' OUTPUT: task:
' OUTPUT:   caught big 8 4095
' OUTPUT:   end big 8
' OUTPUT:   done true
' OUTPUT:   end big 9
' OUTPUT: done
' Errors too big to be in an error slot, which are on the heap, and slots that
' are only as big as what can reach them
import std.task
import std.time

class Big
	var id = 0
	var values as Int64[const 4096]

	function Big( n as Int64 )
		id = n as Int32
		values[4095] = 4095
	endfunction

	function ~Big( )
		std.io.println( "  end big {}", id )
	endfunction
endclass

class Part
	var x = 0

	function ~Part( )
		std.io.println( "  end part" )
	endfunction
endclass

' Large, and its constructor fails after its block is made
class Failing
	var part = Part( )
	var values as Int64[const 64]

	function Failing( reason as String )
		throw reason
	endfunction
endclass

function ThrowBig( n as Int64 )
	throw Big( n )
endfunction

function ThrowSmall( )
	throw std.ErrorType( "small" )
endfunction

function ByType( )
	try
		ThrowBig( 1 )
	catch( e as Big )
		std.io.println( "  caught big {} {}", e.id, e.values[4095] )
	endtry
endfunction

function PassOn( )
	try
		ThrowBig( 2 )
	catch( e as Big )
		std.io.println( "  passing on big {}", e.id )
		throw
	endtry
endfunction

function Rethrow( )
	try
		PassOn( )
	catch( e as Big )
		std.io.println( "  outer caught big {}", e.id )
	endtry
endfunction

function AnyThrown( )
	try
		ThrowBig( 3 )
	catch( e )
		throw e
	endtry
endfunction

function Anything( )
	try
		AnyThrown( )
	catch( e )
		if e is Big then
			std.io.println( "  is big {}", e.id )
		endif
		switch e
		case Big
			std.io.println( "  case big {}", e.id )
		default
			std.io.println( "  wrong" )
		endswitch
	endtry
endfunction

function Keep( ) as Int32
	try
		ThrowBig( 4 )
	catch( e as Big )
		var kept = e
		std.io.println( "  kept big {}", kept.id )
	endtry
	return 0
endfunction

function Constructor( )
	try
		throw Failing( "no" )
	catch( _ as String )
		std.io.println( "  constructor failed" )
	catch( _ as Failing )
		std.io.println( "  wrong" )
	endtry
endfunction

' A FINALLY that catches errors of its own while another is leaving
function Leaving( )
	try
		ThrowBig( 5 )
	finally
		try
			ThrowSmall( )
		catch( e as std.ErrorType )
			std.io.println( "  inner caught {}", e.message( ) )
		endtry
		try
			ThrowBig( 6 )
		catch( e as Big )
			std.io.println( "  inner caught big {}", e.id )
		endtry
	endtry
endfunction

function RunFinally( )
	try
		Leaving( )
	catch( e as Big )
		std.io.println( "  outer caught big {}", e.id )
	endtry
endfunction

function Both( big as Boolean )
	if big then
		ThrowBig( 7 )
	endif
	ThrowSmall( )
endfunction

' The inner TRY's slot takes both, and only one goes on
function Mixed( big as Boolean )
	try
		try
			Both( big )
		catch( _ as std.ErrorType )
			std.io.println( "  small here" )
		endtry
	catch( e as Big )
		std.io.println( "  outer caught big {}", e.id )
	endtry
endfunction

' Just small enough to be in a slot
class Medium
	var values as Int64[const 30]

	function Medium( )
		values[29] = 29
	endfunction
endclass

' Throws only ErrorType, but its caller's slot has to hold a Medium, which is
' put there before it is caught
function CatchesMedium( medium as Boolean )
	try
		if medium then
			throw Medium( )
		endif
		ThrowSmall( )
	catch( e as Medium )
		std.io.println( "  caught medium {}", e.values[29] )
	endtry
endfunction

function ChangesMedium( )
	try
		throw Medium( )
	catch( e as Medium )
		e.values[29] = e.values[29] + 1
		throw
	endtry
endfunction

function Shared( )
	try
		CatchesMedium( true )
		CatchesMedium( false )
	catch( _ as std.ErrorType )
		std.io.println( "  passed on small" )
	endtry
	try
		ChangesMedium( )
	catch( e as Medium )
		std.io.println( "  changed medium {}", e.values[29] )
	endtry
	' Thrown again, and caught before it leaves the CATCH
	try
		throw Medium( )
	catch( _ as Medium )
		try
			throw
		catch( again as Medium )
			std.io.println( "  again medium {}", again.values[29] )
		endtry
	endtry
endfunction

' A large error elsewhere does not make this function's frame large
function Down( n as Int64 ) as Int64
	if n = 0 then
		return 0
	endif
	var below = 0 as Int64
	try
		if n < 0 then
			ThrowSmall( )
		endif
		below = Down( n - 1 )
	catch( _ as std.ErrorType )
		below = -1
	endtry
	return (below + n) % 1000003
endfunction

function InTask( n as Int64 ) as Int64
	throw Big( n )
endfunction

function Tasks( )
	try
		_ = std.task.wait( std.task.run( function( ) InTask( 8 ) ) )
	catch( e as Big )
		std.io.println( "  caught big {} {}", e.id, e.values[4095] )
	endtry
	' Finished but never waited for, so its error is destroyed with it
	var unused = std.task.run( function( ) InTask( 9 ) )
	std.io.println( "  done {}", std.task.wait_for( unused, std.time.seconds( 60 ) ) )
endfunction

function Main( _ as String[] ) as Int32
	std.io.println( "by type:" )
	ByType( )
	std.io.println( "rethrow:" )
	Rethrow( )
	std.io.println( "anything:" )
	Anything( )
	std.io.println( "moved out:" )
	_ = Keep( )
	std.io.println( "constructor:" )
	Constructor( )
	std.io.println( "finally:" )
	RunFinally( )
	std.io.println( "mixed:" )
	std.io.println( "  inner passes on big 7" )
	Mixed( true )
	Mixed( false )
	std.io.println( "shared:" )
	Shared( )
	std.io.println( "recursion: {}", Down( 1000 ) )
	std.io.println( "task:" )
	Tasks( )
	std.io.println( "done" )
	return 0
endfunction
