' EXPECT: error A payload binding in is has to be the whole if condition
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Empty
	if v is V.Number( n ) and n > 0 then
		return 1
	endif
	return 0
endfunction
