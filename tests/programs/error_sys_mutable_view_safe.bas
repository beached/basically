' EXPECT: error unsafe function

function Main( ) as Int32
	var a = UInt32[4]
	var h as Handle
	var mv = std.sys.mutable_view( UInt32, h, 4 )
	return 0
endfunction
