' EXPECT: error std.refl.isprivate needs a member variable
function Main( ) as Int32
	var x = 1
	const b = std.refl.isprivate( x )
	return 0
endfunction
