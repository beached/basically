' EXPECT: error export function bad_throw can throw, and an error cannot pass through C
export function bad_throw( x as Int32 ) as Int32
	if x < 0 then
		throw std.ErrorType( "negative" )
	endif
	return x
endfunction

function Main( ) as Int32
	return 0
endfunction
