' EXPECT: trap
variant Status
	Text as String
	Empty
endvariant

function Main( ) as Int32
	var s = Status.Empty
	foreach alt in std.refl.alternatives( Status )
		if alt.name = "Text" then
			var t = std.refl.payload( s, alt )
			std.io.println( "{}", t )
		endif
	next
	return 0
endfunction
