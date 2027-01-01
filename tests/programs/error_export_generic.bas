' EXPECT: error export function id cannot be generic
export function id( of T )( x as T ) as T
	return x
endfunction

function Main( ) as Int32
	return 0
endfunction
