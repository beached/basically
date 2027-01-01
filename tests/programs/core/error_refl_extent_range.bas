' EXPECT: error out of range
function Main( ) as Int32
	const n = std.refl.extent( Int32[const 4], 1 )
	return n as Int32
endfunction
