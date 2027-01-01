' EXPECT: error const x cannot be worked out while compiling
' A constant cannot start a process, as the compiler works it out by running it.
' What stops it first is not said here, as any of several things on the way do
import std.process

function Run( ) as Int64
	var child = std.process.start( std.process.Command( "true" ) )
	return child.id( )
endfunction

const x = Run( )

function Main( ) as Int32
	return 0
endfunction
