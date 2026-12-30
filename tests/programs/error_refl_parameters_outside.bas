' EXPECT: error std.refl.parameters requires a function from a FOREACH over std.refl.constructors or std.refl.overloads
function Main( ) as Int32
	foreach p in std.refl.parameters( 5 )
		std.io.println( p.name )
	next
	return 0
endfunction
