' EXPECT: error Class alignment 2 is less than the natural alignment 8

class BadAlign align( 2 )
	var x as Int64
endclass

function Main( ) as Int32
	var b as BadAlign
	_ = b
	return 0
endfunction
