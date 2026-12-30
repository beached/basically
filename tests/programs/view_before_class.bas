' EXPECT: exit 0
' OUTPUT: h 5
' Classes that view a String in their signatures, whichever class is checked
' first
class First
	var input as View( of String )

	function First( v as View( of String ) )
		input = v
	endfunction
endclass

class Second
	function length( v as View( of String ) ) as Int64
		return v.size( )
	endfunction
endclass

function Main( ) as Int32
	var a = "hello"
	var first = First( a.view( ) )
	std.io.dumpln( " ", first.input[0], Second( ).length( a.view( ) ) )
	return 0
endfunction
