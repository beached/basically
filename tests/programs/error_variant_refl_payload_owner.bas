' EXPECT: error std.refl.payload: A.Text is not an alternative of B
variant A
	Text as Int64
endvariant

variant B
	Text as Int64
endvariant

function Main( ) as Int32
	var b = B.Text( 42 )
	foreach alt in std.refl.alternatives( A )
		var x = std.refl.payload( b, alt )
		return x as Int32
	next
	return 0
endfunction
