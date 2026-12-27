' EXPECT: error A CONST cannot be assigned to
variant V
	Text as String
	Number as Int64
	Empty
endvariant

const c = V.Number( 1 )

function Main( ) as Int32
	if c is V.Number( n mutable ) then
		n = 2
	endif
	return 0
endfunction
