' EXPECT: error In CLASS A( of Int32[] ): Arrays of arrays are not supported
class A( of T )
	var x as T[]
endclass
function Main( args as String[] ) as Int32
	var a as A( of Int32[] )
	return 0
endfunction
