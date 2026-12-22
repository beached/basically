' EXPECT: exit 0
function Main( args as String[] ) as Int32
	if not AddOverflows( Int8( 100 ), Int8( 100 ) ) then
		return 1
	endif
	if AddOverflows( Int8( 100 ), Int8( 27 ) ) then
		return 2
	endif
	if not SubOverflows( UInt32( 1 ), UInt32( 2 ) ) then
		return 3
	endif
	if not MulOverflows( Int64( 4611686018427387904 ), Int64( 2 ) ) then
		return 4
	endif
	' The operations themselves wrap
	if Int8( 100 ) + 100 <> -56 then
		return 5
	endif
	return 0
endfunction
