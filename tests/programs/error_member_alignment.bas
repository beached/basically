' EXPECT: error Member alignment 2 is less than the type alignment 8

class BadMember
	var x as Int64 align( 2 )
endclass

function Main( ) as Int32
	var b as BadMember
	_ = b
	return 0
endfunction
