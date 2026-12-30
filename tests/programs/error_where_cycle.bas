' EXPECT: error The WHERE of F depends on itself
function F( x ) as Int64 where std.refl.is_valid( F( x ) )
	return 1
endfunction

function Main( args as String[] ) as Int32
	var x = std.refl.is_valid( F( 1 ) )
	return 0
endfunction
