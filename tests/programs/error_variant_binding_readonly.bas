' EXPECT: error The payload binding n is read-only
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Number( 1 )
	if v is V.Number( n ) then
		n = 2
	endif
	return 0
endfunction
