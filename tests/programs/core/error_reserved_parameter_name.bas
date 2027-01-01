' EXPECT: error Expected parameter name, but 'lib' is a reserved word
function F( lib as Int64 ) as Int64
	return lib
endfunction

function Main( )
	println( "{}", F( 1 ) )
endfunction
