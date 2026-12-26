' EXPECT: trap view.align

unsafe function Main( ) as Int32
	var raw = UInt8[16]
	var h = std.sys.offset( std.sys.handle_to( raw ), 1 )
	var mv = std.sys.mutable_view( UInt64, h, 1 )
	mv[0] = 42u
	return 0
endfunction
