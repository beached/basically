' EXPECT: exit 0
' OUTPUT: 0 2 2 3
' OUTPUT: 0 1.5
' An array type named by an ALIAS makes its default value, or a copy
alias Numbers = Int32[]
alias Row = Int64[const 3]
alias Points = Point[const 2]

class Point
	var x = 1.5
endclass

function Main( args as String[] ) as Int32
	var none = Numbers( )
	var some = { 1, 2 } as Int32[]
	var copy = Numbers( some )
	some.append( 3 )
	copy[0] = 9
	std.io.println( none.size( ) as String + " " + copy.size( ) as String + " " + Numbers( { 1, 2 } ).size( ) as String + " " + some.size( ) as String )
	std.io.println( Row( )[2] as String + " " + Points( )[1].x as String )
	return 0
endfunction
