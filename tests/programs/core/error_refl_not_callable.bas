' EXPECT: error std.refl.overloads: Plain has no operator ()
class Plain
	var x = 0
endclass

function Main( ) as Int32
	foreach f in std.refl.overloads( Plain )
		std.io.println( f.name )
	next
	return 0
endfunction
