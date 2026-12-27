' EXPECT: error Constant alignment 2 is less than the type alignment 8

const bad align( 2 ) = { 1, 2 } as Int64[const 2]

function Main( ) as Int32
	std.io.println( "{}", bad[0] )
	return 0
endfunction
