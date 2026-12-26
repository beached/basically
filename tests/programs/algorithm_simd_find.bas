' EXPECT: exit 0
' SIMD fast-path correctness tests for find, contains, equal, mismatch,
' starts_with, ends_with, search, and adjacent_find across scalar types and
' vector-width boundaries (0..70, unaligned sub-views, NaN floats).
import std.algorithm

alias algo = std.algorithm

function Main( ) as Int32
	' Test UInt8 across lengths 0..70 with match at every position + not found
	for len = 0 to 71
		var arr = UInt8[len]
		for i = 0 to len
			arr[i] = 1 as UInt8
		next
		if algo.find( arr.view( ), 9 as UInt8 ).has_value( ) then
			return 1
		endif
		if len > 0 then
			for pos = 0 to len
				arr[pos] = 9 as UInt8
				var got = algo.find( arr.view( ), 9 as UInt8 )
				if not got.has_value( ) or got.value( ) <> pos then
					return 2
				endif
				arr[pos] = 1 as UInt8
			next
		endif
	next

	' Unaligned sub-view and non-zero start
	var bytes = UInt8[100]
	for i = 0 to 100
		bytes[i] = ( i % 10 ) as UInt8
	next
	bytes[37] = 77 as UInt8
	bytes[73] = 77 as UInt8
	if algo.find( bytes.view( 3, 94 ), 77 as UInt8 ).value( ) <> 34 then
		return 3
	endif
	if algo.find( bytes.view( 3, 94 ), 77 as UInt8, 35 ).value( ) <> 70 then
		return 4
	endif

	' Byte[] and Char8[]
	var raw = Byte[40]
	raw[35] = ( 200 as UInt8 ) as Byte
	if algo.find( raw.view( ), ( 200 as UInt8 ) as Byte ).value( ) <> 35 then
		return 5
	endif
	var chars = "abcdefghijklmnopqrstuvwxyz0123456789!@#".code_units( )
	if algo.find( chars.view( ), "!".code_units( )[0] ).value( ) <> 36 then
		return 6
	endif

	' Int16, Int32, Int64, Float32, Float64
	var i16 = Int16[50]
	i16[41] = -321 as Int16
	if algo.find( i16.view( ), -321 as Int16 ).value( ) <> 41 then
		return 7
	endif

	var i32 = Int32[50]
	i32[33] = 123456 as Int32
	if algo.find( i32.view( ), 123456 as Int32 ).value( ) <> 33 then
		return 8
	endif

	var i64 = Int64[50]
	i64[49] = -9876543210
	if algo.find( i64.view( ), -9876543210 ).value( ) <> 49 then
		return 9
	endif

	' Float64 including NaN (NaN never equals NaN in find or equal/mismatch)
	var f64 = Float64[20]
	for i = 0 to 20
		f64[i] = i as Float64
	next
	var not_a_num = 0.0 / 0.0
	f64[11] = not_a_num
	if algo.find( f64.view( ), 17.0 ).value( ) <> 17 then
		return 10
	endif
	if algo.find( f64.view( ), not_a_num ).has_value( ) then
		return 11
	endif
	var f64_copy = f64
	if algo.equal( f64.view( ), f64_copy.view( ) ) then
		return 12
	endif
	if algo.mismatch( f64.view( ), f64_copy.view( ) ).value( ) <> 11 then
		return 13
	endif

	' mismatch, equal, starts_with, ends_with across vector boundaries
	var a = Int32[67]
	var b = Int32[67]
	for i = 0 to 67
		a[i] = i as Int32
		b[i] = i as Int32
	next
	if not algo.equal( a.view( ), b.view( ) ) or algo.mismatch( a.view( ), b.view( ) ).has_value( ) then
		return 14
	endif
	b[65] = -1 as Int32
	if algo.equal( a.view( ), b.view( ) ) or algo.mismatch( a.view( ), b.view( ) ).value( ) <> 65 then
		return 15
	endif
	if not algo.starts_with( a.view( ), b.view( 0, 65 ) ) or algo.starts_with( a.view( ), b.view( 0, 66 ) ) then
		return 16
	endif
	if not algo.ends_with( a.view( ), a.view( 30, 37 ) ) or algo.ends_with( a.view( ), b.view( 30, 37 ) ) then
		return 17
	endif

	' adjacent_find across vector boundaries
	var adj = Int32[45]
	for i = 0 to 45
		adj[i] = i as Int32
	next
	if algo.adjacent_find( adj.view( ) ).has_value( ) then
		return 18
	endif
	adj[39] = 38 as Int32
	if algo.adjacent_find( adj.view( ) ).value( ) <> 38 then
		return 19
	endif

	' search across vector boundaries
	var hay = UInt8[80]
	for i = 0 to 80
		hay[i] = ( i % 29 ) as UInt8
	next
	hay[58] = 90 as UInt8
	hay[59] = 91 as UInt8
	hay[60] = 92 as UInt8
	hay[61] = 93 as UInt8
	var ndl = { 90 as UInt8, 91 as UInt8, 92 as UInt8, 93 as UInt8 } as UInt8[]
	if algo.search( hay.view( ), ndl.view( ) ).value( ) <> 58 then
		return 20
	endif

	' find_last across lengths 0..70 with match at every position + multiple matches
	for len = 0 to 71
		var arr = UInt8[len]
		for i = 0 to len
			arr[i] = 1 as UInt8
		next
		if algo.find_last( arr.view( ), 9 as UInt8 ).has_value( ) then
			return 21
		endif
		if len > 0 then
			arr[0] = 9 as UInt8
			for pos = 0 to len
				arr[pos] = 9 as UInt8
				var got = algo.find_last( arr.view( ), 9 as UInt8 )
				if not got.has_value( ) or got.value( ) <> pos then
					return 22
				endif
				if pos > 0 then
					arr[pos] = 1 as UInt8
				endif
			next
		endif
	next

	' find_end across vector boundaries (multiple occurrences)
	hay[5] = 90 as UInt8
	hay[6] = 91 as UInt8
	hay[7] = 92 as UInt8
	hay[8] = 93 as UInt8
	if algo.find_end( hay.view( ), ndl.view( ) ).value( ) <> 58 then
		return 23
	endif
	if algo.find_end( hay.view( 0, 50 ), ndl.view( ) ).value( ) <> 5 then
		return 24
	endif

	' find_first_of across vector boundaries (UInt8 and Int32)
	var ffo_u8 = UInt8[75]
	for i = 0 to 75
		ffo_u8[i] = 1 as UInt8
	next
	ffo_u8[67] = 5 as UInt8
	ffo_u8[42] = 7 as UInt8
	if algo.find_first_of( ffo_u8.view( ), { 5 as UInt8, 7 as UInt8, 9 as UInt8 } as UInt8[] ).value( ) <> 42 then
		return 25
	endif
	if algo.find_first_of( ffo_u8.view( ), { 5 as UInt8, 7 as UInt8, 9 as UInt8 } as UInt8[], 43 ).value( ) <> 67 then
		return 26
	endif

	var ffo_i32 = Int32[50]
	for i = 0 to 50
		ffo_i32[i] = 0 as Int32
	next
	ffo_i32[37] = -42 as Int32
	if algo.find_first_of( ffo_i32.view( ), { 11 as Int32, -42 as Int32, 99 as Int32 } as Int32[] ).value( ) <> 37 then
		return 27
	endif

	return 0
endfunction
