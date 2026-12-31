' EXPECT: error needs std.is_callable
' A std.Source gives a View of bytes, so work must take one
import std.source

function Main( ) as Int32
	var source as std.Source( of String )
	source.read( "text", function( s as String ) std.io.println( s ) )
	return 0
endfunction
