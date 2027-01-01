' EXPECT: exit 0
' FLAGS: -fwrapv
function Main( ) as Int32
	if not std.add_overflows( 100i8, 100i8 ) then
		return 1
	endif
	if std.add_overflows( 100i8, 27i8 ) then
		return 2
	endif
	if not std.sub_overflows( 1u32, 2u32 ) then
		return 3
	endif
	if not std.mul_overflows( 4611686018427387904i64, 2i64 ) then
		return 4
	endif
	' The operations themselves wrap
	if 100i8 + 100 <> -56 then
		return 5
	endif
	return 0
endfunction
