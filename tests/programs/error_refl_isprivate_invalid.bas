' EXPECT: error std.refl.is_private needs a member variable
function Main( ) as Int32
	var x = 1
	const b = std.refl.is_private( x )
	return 0
endfunction
