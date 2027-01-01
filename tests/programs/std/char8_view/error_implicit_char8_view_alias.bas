' EXPECT: error Cannot pass a view of s to a call that also changes it

import std.char8_view

function ReadAndMutate( v as std.Char8View, s as String mutable ) as Int64
	s.append( "!" )
	return v.size( )
endfunction

function Main( ) as Int32
	var s = "hello"
	_ = ReadAndMutate( s, s )
	return 0
endfunction
