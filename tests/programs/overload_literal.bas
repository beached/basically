' EXPECT: exit 0
' OUTPUT: integer float integer
' A number's literal only matches a parameter of a type it can have
function Kind( x as Float64 ) as String
	return "float"
endfunction

function Kind( x as Int32 ) as String
	return "integer"
endfunction

function Kind( x as String ) as String
	return "string"
endfunction

function Main( args as String[] ) as Int32
	std.io.println( "{} {} {}", Kind( 1 ), Kind( 1.5 ), Kind( -2 ) )
	return 0
endfunction
