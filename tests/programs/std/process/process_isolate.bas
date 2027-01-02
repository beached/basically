' EXPECT: exit 0
' NATIVE ONLY
' OUTPUT: 42
' OUTPUT: 3 abc
' OUTPUT: parse error: bad input
' OUTPUT: the isolated task failed
' OUTPUT: the index was 7
' OUTPUT: cancelled
import std.process
import std.task
import std.time

class ParseError
	var text = ""

	function ParseError( )
	endfunction

	function ParseError( readonly text as String )
		self.text = text
	endfunction
endclass

customize std.Binary( of ParseError )
	function write( out as std.binary.Writer mutable, readonly value as ParseError )
		out.write( value.text )
	endfunction

	function read( from as std.binary.Reader mutable ) as ParseError
		return ParseError( from.read( String ) )
	endfunction
endcustomize

class Document
	var count = 0
	var name = ""
endclass

function Double( value as Int64 ) as Int64
	return value * 2
endfunction

function Parse( readonly bytes as String ) as Document
	var result as Document
	result.count = bytes.size( )
	result.name = bytes
	return result
endfunction

function Reject( readonly text as String ) as Int64
	throw ParseError( text )
endfunction

function Crash( index as Int64 ) as Int64
	var values = Int64[3]
	return values[index]
endfunction

function Forever( ignored as Int64 ) as Int64
	var slept = 0
	while slept < ignored * 1000
		std.time.sleep( std.time.seconds( 1 ) )
		slept += 1
	wend
	return slept
endfunction

unsafe function Main( ) as Int32
	std.io.println( "{}", std.task.wait( std.process.isolate( Double, 21 ) ) )
	var document = std.task.wait( std.process.isolate( Parse, "a" + "bc" ) )
	std.io.println( "{} {}", document.count - 0, document.name )

	try
		_ = std.task.wait( std.process.isolate( Reject, "bad input" ) )
	catch( error as ParseError )
		std.io.println( "parse error: {}", error.text )
	endtry

	try
		_ = std.task.wait( std.process.isolate( Crash, 7 ) )
	catch( error as std.process.IsolatedError )
		_ = error
		std.io.println( "the isolated task failed" )
	endtry

	try
		throw "the index was 7"
	catch( text as String )
		std.io.println( "{}", text )
	endtry

	try
		_ = std.task.wait( std.task.timeout( std.process.isolate( Forever, 1 ), std.time.seconds( 1 ) ) )
	catch( _ )
		std.io.println( "cancelled" )
	endtry
	return 0
endfunction
