' EXPECT: error ENUM Three has 3 values, but dispatch table only has 2 handlers
enum Three
	A = 0
	B = 1
	C = 2
endenum

function Main( ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro,
		macro( )
			x = 2
		endmacro
	)
	d( Three.A )
	return x as Int32
endfunction
