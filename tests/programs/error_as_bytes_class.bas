' EXPECT: error std.as_bytes cannot view K
class K
	var a = 1
endclass

function Main( _ as String[] ) as Int32
	var k as K
	std.io.println( std.as_bytes( k ).size( ) )
	return 0
endfunction
