' EXPECT: error both export the C symbol "math_add".  Give one of them a different C name with ALIAS "..."
namespace math
	export function add( a as Int32, b as Int32 ) as Int32
		return a + b
	endfunction

	export function add( a as Float64, b as Float64 ) as Float64
		return a + b
	endfunction
endnamespace

function Main( ) as Int32
	return 0
endfunction
