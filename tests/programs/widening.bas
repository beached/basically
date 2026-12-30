' EXPECT: exit 44
function Add( a as Int64, b as Int64 ) as Int64
	return a + b
endfunction

function Main( ) as Int32
	var a = 4i8
	var b = 30i32
	var c = a + b
	return Add( c, 10i16 ) as Int32
endfunction
