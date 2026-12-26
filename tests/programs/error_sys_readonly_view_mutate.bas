' EXPECT: error

unsafe function Main( ) as Int32
	var a = UInt32[4]
	var rv = std.sys.readonly_view( UInt32, std.sys.handle_of( a ), 4 )
	rv[0] = 1 as UInt32
	return 0
endfunction
