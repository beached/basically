' EXPECT: exit 0
' OUTPUT: number 3 4 5 number 5
' OUTPUT: number 5 number 3
' OUTPUT: 2 4 6
' CONSTs worked out by functions that can throw, but here do not
class Bad
	function message( ) as String
		return "bad"
	endfunction
endclass

class Pair
	var a = 0
	var name = ""

	function Pair( )
	endfunction
endclass

function First( n as Int64 ) as Int64
	if n > 5 then
		throw Bad( )
	endif
	return n
endfunction

function Text( n as Int64 ) as String
	return std.format( "number {}", First( n ) )
endfunction

function Values( n as Int64 ) as Int64[]
	var result = { First( n ), 2 } as Int64[]
	return result
endfunction

function Make( n as Int64 ) as Pair
	var result = Pair( )
	result.a = First( n )
	result.name = Text( n )
	return result
endfunction

const text = Text( 3 )
const values = Values( 4 )
const pair = Make( 5 )
const a = First( 2 )
const b = a + First( a )

function Twice( ) as Int64
	return a + b
endfunction

const c = Twice( )

function Main( ) as Int32
	std.io.println( "{} {} {} {}", text, values[0], pair.a, pair.name )
	var copy = pair
	var other = text
	std.io.println( "{} {}", copy.name, other )
	std.io.println( "{} {} {}", a, b, c )
	return c as Int32 - 6
endfunction
