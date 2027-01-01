' EXPECT: error std.refl.underlying_type needs an enum
function Main( ) as Int32
	var x as std.refl.underlying_type( Int32 )
	return x
endfunction
