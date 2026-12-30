' EXPECT: exit 0
' A function that is checked for one CONST can use a CONST written after it
function twice( ) as Int64
	return limit * 2
endfunction

const doubled = twice( )

const limit = 21

function Main( )
	std.assert( doubled = 42 )
endfunction
