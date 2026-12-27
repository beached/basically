' EXPECT: exit 0
' OUTPUT: OK
' Tests for std.sys.mutable_view, std.sys.readonly_view, and vector std.sys.store

function SumView( v as View( of UInt32[] ) ) as UInt32
	var total = 0 as UInt32
	foreach x in v
		total = total + x
	next
	return total
endfunction

function DoubleView( mv as MutableView( of UInt32[] ) )
	for i = 0 to mv.size( )
		mv[i] = mv[i] * ( 2 as UInt32 )
	next
endfunction

unsafe function TestSysViews( ) as Boolean
	var buf = UInt32[8]
	for i = 0 to 8
		buf[i] = ( i + 1 ) as UInt32
	next

	' MutableView from Handle: mutate via safe helper and via std.simd.store
	var h = std.sys.handle_to( buf )
	scope
		var mv = std.sys.mutable_view( UInt32, h, 8 )
		DoubleView( mv )
		var v4 = std.simd.UInt32x4( 100, 200, 300, 400 )
		std.simd.store( v4, mv, 4 )
	endscope

	' Expected: 2, 4, 6, 8, 100, 200, 300, 400 -> sum = 1020
	var rh = std.sys.handle_of( buf )
	scope
		var rv = std.sys.readonly_view( UInt32, rh, 8 )
		if SumView( rv ) <> ( 1020 as UInt32 ) then
			std.io.println( "FAIL sum: {}", SumView( rv ) )
			return false
		endif
		var loaded = std.simd.UInt32x4( rv, 4 )
		if not std.simd.all( loaded = std.simd.UInt32x4( 100, 200, 300, 400 ) ) then
			std.io.println( "FAIL load from readonly_view: {}", loaded )
			return false
		endif
	endscope

	' Empty view with null Handle is allowed
	var null_h as Handle
	scope
		var empty_rv = std.sys.readonly_view( UInt32, null_h, 0 )
		var empty_mv = std.sys.mutable_view( UInt32, null_h, 0 )
		if empty_rv.size( ) <> 0 or empty_mv.size( ) <> 0 then
			return false
		endif
	endscope

	' std.sys.store with a SIMD vector (unaligned)
	var raw = UInt8[20]
	var raw_h = std.sys.handle_to( raw )
	var vec = std.simd.UInt8x16( 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 )
	std.sys.store( std.sys.offset( raw_h, 3 ), vec )
	var read_back = std.simd.UInt8x16( raw, 3 )
	if not std.simd.all( read_back = vec ) then
		std.io.println( "FAIL sys.store vec: {}", read_back )
		return false
	endif
	return true
endfunction

function Main( ) as Int32
	if not TestSysViews( ) then
		return 1
	endif
	std.io.println( "OK" )
	return 0
endfunction
