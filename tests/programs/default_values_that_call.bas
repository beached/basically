' EXPECT: exit 0
' OUTPUT: 10 5 7
' OUTPUT: 4 ab! 12
' A default value can call functions of the library and of the program, in
' functions, methods and constructors

const extra = 2

function joined_size( v as Int64 = ( "temporary" + "!" ).size( ) ) as Int64
	return v
endfunction

function inner( v as Int64 = 5 ) as Int64
	return v
endfunction

function outer( v as Int64 = inner( ) + extra ) as Int64
	return v
endfunction

class C
	var text as String

	function C( start as String = "a" + "b" )
		text = start
	endfunction

	function sized( v as Int64 = joined_size( ) - 6 ) as Int64
		return v
	endfunction

	function with( suffix as String = "!" + "" ) as String
		return text + suffix
	endfunction
endclass

function Main( _ as String[] ) as Int32
	std.io.dumpln( " ", joined_size( ), inner( ), outer( ) )
	var c = C( )
	std.io.dumpln( " ", c.sized( 4 ), c.with( ), outer( joined_size( ) + extra ) )
	return 0
endfunction
