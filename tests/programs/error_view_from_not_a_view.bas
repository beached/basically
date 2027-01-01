' EXPECT: error f has from, but its result is not a view
function f( readonly _ as String ) as Int64 from s
	return 1
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
