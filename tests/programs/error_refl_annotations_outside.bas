' EXPECT: error std.refl.annotations can only be what a foreach loops over
class Foo
	var x = 1
endclass

function Main( ) as Int32
	var a = std.refl.annotations( Foo )
	_ = a
	return 0
endfunction
