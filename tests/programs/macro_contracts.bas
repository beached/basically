' EXPECT: exit 0
' OUTPUT: 25
' OUTPUT: 15
' OUTPUT: 7

macro SafeSquare( x as Int64 ) as Int64
	Pre( x >= 0, "x must be non-negative" )
	Post( Result >= 0 )
	return x * x
endmacro

function Main( ) as Int32
	' Named macro with Pre/Post
	std.io.println( "{}", SafeSquare( 5 ) )

	' Macro lambda with Pre/Post (including captured variable)
	var limit = 100
	var add_checked = macro( a as Int64, b as Int64 ) as Int64
		Pre( a >= 0 and b >= 0 )
		Post( Result <= limit )
		return a + b
	endmacro
	std.io.println( "{}", add_checked( 7, 8 ) )

	' Dispatch table macro handlers with Pre/Post on captures and params
	var pc = 0
	var acc = 0
	var d = std.make_dispatch_table(
		macro( ) as Boolean
			Pre( pc >= 0 )
			Post( acc >= 0 )
			acc = acc + 3
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			Pre( pc >= 0 )
			Post( acc >= 0 )
			acc = acc + 4
			pc = pc + 1
			return true
		endmacro,
		macro( ) as Boolean
			Pre( acc >= 0 )
			return false
		endmacro
	)
	var code = { 0 as UInt8, 1 as UInt8, 2 as UInt8 }
	while d( code[pc] )
	wend
	std.io.println( "{}", acc )
	return 0
endfunction
