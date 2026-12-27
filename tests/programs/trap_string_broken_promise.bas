' EXPECT: trap
' FLAGS: --check-std-post
' MESSAGE: not valid UTF-8

' A debug build checks a promise_valid_data promise
function Main( )
	var bytes = Byte[1]
	bytes[0] = 255u8 as Byte
	_ = String( bytes, std.optimization.promise_valid_data )
endfunction
