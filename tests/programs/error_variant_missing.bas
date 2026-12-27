' EXPECT: error has no CASE for V.Text, V.Number
variant V
	Text as String
	Number as Int64
	Empty
endvariant

function Main( ) as Int32
	var v = V.Empty
	switch v
	case V.Empty
		return 0
	endswitch
	return 1
endfunction
