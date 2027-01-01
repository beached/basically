' EXPECT: error ...expression expands a pack, but this function has none
function Twice( value as Int64 ) as Int64
	return value * 2
endfunction

function Main( ) as Int32
	var value = 1
	return Twice( ...value + 1 ) as Int32
endfunction
