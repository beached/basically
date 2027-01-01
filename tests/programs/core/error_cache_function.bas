' EXPECT: error cache only applies to member variables: private cache var
class Numbers
	private cache function Total( ) as Int64
		return 0
	endfunction
endclass

function Main( args as String[] ) as Int32
	return 0
endfunction
