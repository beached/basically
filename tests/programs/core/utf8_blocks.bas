' EXPECT: exit 0
' OUTPUT: placed: 0 wrong
' OUTPUT: random: 0 wrong
' OUTPUT: chars: 0 wrong
' UTF-8 is checked 32 units at a time, so each right and wrong sequence is put
' at every place around the ends of the blocks, and compared with a check that
' goes one byte at a time

function Continues( readonly bytes as Byte[], at as Int64, low as UInt8, high as UInt8 ) as Boolean
	if at >= bytes.size( ) then
		return false
	endif
	var unit = bytes[at] as UInt8
	return unit >= low and unit <= high
endfunction

' The table of well formed byte sequences in the Unicode standard
function Expected( readonly bytes as Byte[] ) as Boolean
	var at = 0
	while at < bytes.size( )
		var unit = bytes[at] as UInt8
		if unit < 128u8 then
			at = at + 1
			continue
		endif
		var more = 0
		var low = 128u8
		var high = 191u8
		if unit >= 194u8 and unit <= 223u8 then
			more = 1
		elseif unit >= 224u8 and unit <= 239u8 then
			more = 2
			if unit = 224u8 then
				low = 160u8
			elseif unit = 237u8 then
				high = 159u8
			endif
		elseif unit >= 240u8 and unit <= 244u8 then
			more = 3
			if unit = 240u8 then
				low = 144u8
			elseif unit = 244u8 then
				high = 143u8
			endif
		else
			return false
		endif
		for n = 1 to more + 1
			if not Continues( bytes, at + n, low, high ) then
				return false
			endif
			low = 128u8
			high = 191u8
		next
		at = at + more + 1
	wend
	return true
endfunction

function Agrees( readonly bytes as Byte[] ) as Boolean
	return std.try_decode_utf8( bytes ).has_value( ) = Expected( bytes )
endfunction

function Random( seed as UInt64 mutable ) as UInt64
	seed = seed.mul_wrapped( 6364136223846793005u64 ).add_wrapped( 1442695040888963407u64 )
	return seed >> 24
endfunction

function Main( ) as Int32
	' Whole code points, cut off ones, overlong ones, surrogates, ones past
	' U+10FFFF and units that no UTF-8 has
	var pieces = { { 195u8, 169u8 }, { 230u8, 156u8, 172u8 }, { 240u8, 159u8, 152u8, 128u8 }, { 244u8, 143u8, 191u8, 191u8 }, { 237u8, 159u8, 191u8 }, { 238u8, 128u8, 128u8 }, { 128u8 }, { 191u8 }, { 195u8 }, { 230u8, 156u8 }, { 240u8, 159u8, 152u8 }, { 192u8, 175u8 }, { 193u8, 191u8 }, { 224u8, 128u8, 128u8 }, { 224u8, 159u8, 191u8 }, { 240u8, 128u8, 128u8, 128u8 }, { 240u8, 143u8, 191u8, 191u8 }, { 237u8, 160u8, 128u8 }, { 237u8, 191u8, 191u8 }, { 244u8, 144u8, 128u8, 128u8 }, { 245u8, 128u8, 128u8, 128u8 }, { 248u8, 136u8, 128u8, 128u8 }, { 254u8 }, { 255u8 }, { 195u8, 169u8, 169u8 }, { 230u8, 65u8, 172u8 } }
	var wrong = 0
	for length = 0 to 100
		for at = 0 to length + 1
			foreach piece in pieces
				var bytes as Byte[]
				for n = 0 to at
					bytes.append( 97u8 as Byte )
				next
				foreach unit in piece
					bytes.append( unit as Byte )
				next
				for n = at to length
					bytes.append( 97u8 as Byte )
				next
				if not Agrees( bytes ) then
					wrong = wrong + 1
				endif
			next
		next
	next
	std.io.println( "placed: {} wrong", wrong )

	var seed = 12345u64
	wrong = 0
	for round = 0 to 20000
		var bytes as Byte[]
		var length = ( Random( seed ) % 200u64 ) as Int64
		var often = Random( seed ) % 30u64 + 1u64
		for n = 0 to length
			if Random( seed ) % often = 0u64 then
				var piece = pieces[( Random( seed ) % ( pieces.size( ) as UInt64 ) ) as Int64]
				foreach unit in piece
					bytes.append( unit as Byte )
				next
			else
				bytes.append( 97u8 as Byte )
			endif
		next
		if not Agrees( bytes ) then
			wrong = wrong + 1
		endif
	next
	std.io.println( "random: {} wrong", wrong )

	' "\r\n" is one Char wherever it is
	wrong = 0
	for length = 2 to 100
		for at = 0 to length - 1
			var bytes as Byte[]
			for n = 0 to length
				if n = at then
					bytes.append( 13u8 as Byte )
				elseif n = at + 1 then
					bytes.append( 10u8 as Byte )
				else
					bytes.append( 97u8 as Byte )
				endif
			next
			if std.try_decode_utf8( bytes ).value( ).size( ) <> length - 1 then
				wrong = wrong + 1
			endif
		next
	next
	std.io.println( "chars: {} wrong", wrong )
	return 0
endfunction
