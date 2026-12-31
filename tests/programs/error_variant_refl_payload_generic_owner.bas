' EXPECT: error std.refl.payload: Result( of Int64, std.String ).Ok is not an alternative of Result( of Int64, Boolean )
variant Result( of T, E )
	Ok as T
	Err as E
endvariant

function read_ok( r as Result( of Int64, Boolean ) ) as Int64
	foreach alt in std.refl.alternatives( Result( of Int64, String ) )
		if alt.name = "Ok" then
			return std.refl.payload( r, alt )
		endif
	next
	return 0
endfunction

function Main( ) as Int32
	return 0
endfunction
