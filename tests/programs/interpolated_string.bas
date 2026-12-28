' EXPECT: exit 0
' OUTPUT: Ann is  42, next year 43
' OUTPUT: {x} = 7, value}
' OUTPUT: k is 3 and sum 6
' OUTPUT: nested <Ann> and [  7]
' OUTPUT: 0xff 1.23 14:05
' OUTPUT: 11 a:b 2 1
' OUTPUT: Ann no holes
' OUTPUT: const 12
' OUTPUT: $7 and ${x}
' Interpolated strings, $"text {expression:spec}", are std.format with the
' expressions written where their text goes
import std.time

const size = 12
const described = $"const {size}"

class Person
	var name as String
	var age as Int32
endclass

function Twice( x as Int64 ) as Int64
	return x * 2
endfunction

function Quoted( text as String ) as String
	return $"<{text}>"
endfunction

function Main( _ as String[] ) as Int32
	var p = Person( "Ann", 42 )
	std.io.println( $"{p.name} is {p.age:>3}, next year {p.age + 1}" )

	readonly var x = 7
	std.io.println( $"{{x}} = {x}, value}}" )

	var values = {1, 2, 3}
	std.io.println( $"k is {values[2]} and sum {values[0] + values[1] + values[2]}" )
	std.io.println( $"nested {Quoted( "Ann" )} and {$"[{x:>3}]"}" )

	readonly var when_at = std.time.seconds( 14 * 3600 + 5 * 60 )
	std.io.println( $"{255:#x} {1.23456:.2} {when_at:%H:%M}" )
	std.io.println( $"{Twice( x ) - 3} {"a:b"} {(x - 5)} { {1, 2}[0] }" )
	std.io.println( $"{p.name} no holes" )
	std.io.println( described )

	var text = "$" + $"{x} and $" + "{x}"
	std.io.println( text )
	return 0
endfunction
