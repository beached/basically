' EXPECT: exit 0
' OUTPUT: 1
' A CONST worked out by a function while a class names a generic class that
' nothing has made, here as the element of an array member
class Held
	var value as std.Box( of Int64 )[]
endclass

function unit( ) as Int64
	return 1
endfunction

const one = unit( )

function Main( ) as Int32
	var a as Int64[const one]
	std.io.println( a.size( ) )
	return 0
endfunction
