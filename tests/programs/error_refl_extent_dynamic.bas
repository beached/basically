' EXPECT: error std.refl.extent needs a fixed array type
function Main( ) as Int32
	const n = std.refl.extent( Int32[] )
	return n as Int32
endfunction
