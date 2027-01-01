' EXPECT: error std.refl.make_alternative: A.Text is not an alternative of B
variant A
	Text as Int64
endvariant

variant B
	Text as Int64
endvariant

function Main( ) as Int32
	foreach alt in std.refl.alternatives( A )
		var b = std.refl.make_alternative( B, alt, 42 )
		_ = b
	next
	return 0
endfunction
