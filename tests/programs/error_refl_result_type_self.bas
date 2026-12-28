' EXPECT: error The result type of Recurse is asked for while checking it; give it one with AS
function Recurse( n as Int64 )
	foreach f in std.refl.overloads( Recurse )
		var x as std.refl.result_type( f )
		_ = x
	next
	return n
endfunction

function Main( ) as Int32
	return Recurse( 0 ) as Int32
endfunction
