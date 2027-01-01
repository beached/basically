' PROVIDES: std.json.__TokenIndex
' Where the tokens of JSON text are: the {}[],: outside of strings, the quote
' that opens a string and the first byte of a number or literal.  They are found
' 64 bytes at a time.  The whole text is not indexed at once: a window of at most
' capacity positions is held in the object, nothing is allocated, and it is
' filled further as reading goes.  The behind positions before where reading is
' are kept, so that reading can go back to them
namespace std.json
	class __TokenIndex
		' The most entries kept, with room for what one block can write past it
		const capacity = 4096
		' Entries kept behind where reading is, for going back to a value
		const behind = 256
		private var window as UInt32[const 4160]
		private var count = 0
		' The entry that reading is at
		private var current = 0
		' The bytes from first up to indexed have their tokens in window
		private var first = 0
		private var indexed = 0
		' What is carried from one block to the next: whether the first byte is
		' escaped, all ones inside a string, and whether a number or literal goes on
		private var escaped = 0u64
		private var in_string = 0u64
		private var in_scalar = 0u64
		' UTF-8 validation state fused into fill, tracked up to utf8_checked
		private var utf8_before = std.simd.UInt8x32( 0u8 )
		private var utf8_errors = std.simd.UInt8x32( 0u8 )
		private var utf8_incomplete = std.simd.UInt8x32( 0u8 )
		private var utf8_checked = 0

		' The entries ensure has ready from current on: a comma, name, colon and
		' value, and what bounds them
		const headroom = 8

		' Called between values, so that reading an entry never checks for it.
		' Where the text ends, the entries after the last are all its size
		function ensure( readonly input as View( of Byte[] ) )
			if std.optimization.unlikely( count - current < headroom and indexed < input.size( ) ) then
				fill( input )
			endif
		endfunction

		' Where the token ahead entries on starts, or the size when the text has
		' no such token.  ahead is less than headroom
		function peek( ahead as Int64 ) as Int64
			return window[current + ahead] as Int64
		endfunction

		' Moves over entries, and gives the token then at
		function advance( entries as Int64 ) as Int64
			current = current + entries
			return window[current] as Int64
		endfunction

		' Goes to the token that starts at from.  Indexing may only start at a
		' token, not in the middle of one
		function seek( readonly input as View( of Byte[] ), from as Int64 ) as Int64
			if from < first or from >= indexed then
				count = 0
				current = 0
				first = from
				indexed = from
				escaped = 0u64
				in_string = 0u64
				in_scalar = 0u64
				fill( input )
			else
				while current > 0 and ( current >= count or ( window[current] as Int64 ) > from )
					current = current - 1
				wend
				while current < count and ( window[current] as Int64 ) < from
					current = current + 1
				wend
			endif
			ensure( input )
			return peek( 0 )
		endfunction

		' Whether what is indexed ends inside a string
		function is_in_string( ) as Boolean
			return in_string <> 0u64
		endfunction

		' Direct accessors for tight inner loops in SimdReader.skip
		unsafe function __window_data( ) as Handle
			return std.sys.handle_of( window )
		endfunction

		function __current( ) as Int64
			return current
		endfunction

		function __count( ) as Int64
			return count
		endfunction

		function __set_current( pos as Int64 )
			current = pos
		endfunction

		' Indexes until the window is full or the text ends, dropping the oldest
		' entries to make room
		private cold unsafe function fill( readonly input as View( of Byte[] ) )
			var drop = current - behind
			if drop > 0 then
				var keep = count - drop
				if keep > 0 then
					std.copy_to_handle( std.sys.view( UInt32, std.sys.offset( std.sys.handle_of( window ), drop * 4 ), keep ), std.sys.handle_of( window ) )
				endif
				count = keep
				current = current - drop
				first = window[0] as Int64
			endif
			while indexed < input.size( ) and count + 64 <= capacity
				var size = std.math.min( 64, input.size( ) - indexed )
				var bits = 0u64
				if size = 64 then
					when std.target.has( "avx512bw" ) then
						readonly var block = std.simd.UInt8x64( input, indexed )
						if indexed = utf8_checked then
							if std.simd.is_zero( block & std.simd.UInt8x64( 128u8 ) ) then
								utf8_errors = utf8_errors | utf8_incomplete
								utf8_incomplete = std.simd.UInt8x32( 0u8 )
								utf8_before = std.simd.UInt8x32( input, indexed + 32 )
							else
								check_utf8_64( std.simd.UInt8x32( input, indexed ), std.simd.UInt8x32( input, indexed + 32 ) )
							endif
							utf8_checked = indexed + 64
						elseif indexed + 64 > utf8_checked then
							check_utf8_range( input, utf8_checked, indexed + 64 )
							utf8_checked = indexed + 64
						endif
						bits = classify64( block )
					else
						readonly var a = std.simd.UInt8x32( input, indexed )
						readonly var b = std.simd.UInt8x32( input, indexed + 32 )
						if indexed = utf8_checked then
							check_utf8_64( a, b )
							utf8_checked = indexed + 64
						elseif indexed + 64 > utf8_checked then
							check_utf8_range( input, utf8_checked, indexed + 64 )
							utf8_checked = indexed + 64
						endif
						bits = classify( a, b )
					endwhen
				else
					' The zeros that fill the block out are left out of what it gives
					var a = std.simd.load_partial( std.simd.UInt8x32, input, indexed, std.math.min( 32, size ) )
					var b = std.simd.UInt8x32( 0u8 )
					if size > 32 then
						b = std.simd.load_partial( std.simd.UInt8x32, input, indexed + 32, size - 32 )
					endif
					if indexed = utf8_checked then
						check_utf8_64( a, b )
						utf8_checked = indexed + size
					elseif indexed + size > utf8_checked then
						check_utf8_range( input, utf8_checked, indexed + size )
						utf8_checked = indexed + size
					endif
					bits = classify( a, b ) & ( ( 1u64 << size ) - 1u64 )
				endif
				count = count + std.simd.flatten_bits( bits, indexed as UInt32, window.mutable_view( ), count )
				indexed = indexed + size
			wend
			if std.optimization.unlikely( not std.simd.is_zero( utf8_errors ) or ( indexed >= input.size( ) and not std.simd.is_zero( utf8_incomplete ) ) ) then
				refuse_utf8( input )
			endif
			if indexed >= input.size( ) then
				for n = 0 to headroom
					window[count + n] = input.size( ) as UInt32
				next
			endif
		endfunction

		private function check_utf8_64( a as std.simd.UInt8x32, b as std.simd.UInt8x32 )
			readonly var high = std.simd.UInt8x32( 128u8 )
			if std.simd.is_zero( ( a | b ) & high ) then
				utf8_errors = utf8_errors | utf8_incomplete
				utf8_incomplete = std.simd.UInt8x32( 0u8 )
				utf8_before = b
			else
				readonly var last_may_be = std.simd.UInt8x32( 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 239u8, 223u8, 191u8 )
				if std.simd.is_zero( a & high ) then
					utf8_errors = utf8_errors | utf8_incomplete
					utf8_incomplete = std.simd.UInt8x32( 0u8 )
				else
					utf8_errors = utf8_errors | __Utf8Errors( utf8_before, a )
					utf8_incomplete = a.sub_saturated( last_may_be )
				endif
				if std.simd.is_zero( b & high ) then
					utf8_errors = utf8_errors | utf8_incomplete
					utf8_incomplete = std.simd.UInt8x32( 0u8 )
				else
					utf8_errors = utf8_errors | __Utf8Errors( a, b )
					utf8_incomplete = b.sub_saturated( last_may_be )
				endif
				utf8_before = b
			endif
		endfunction

		private cold function check_utf8_range( readonly input as View( of Byte[] ), from as Int64, stop as Int64 )
			readonly var high = std.simd.UInt8x32( 128u8 )
			readonly var last_may_be = std.simd.UInt8x32( 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 239u8, 223u8, 191u8 )
			var pos = from
			while pos < stop
				var n = std.math.min( 32, stop - pos )
				var block = std.simd.load_partial( std.simd.UInt8x32, input, pos, n )
				if std.simd.is_zero( block & high ) then
					utf8_errors = utf8_errors | utf8_incomplete
					utf8_incomplete = std.simd.UInt8x32( 0u8 )
				else
					utf8_errors = utf8_errors | __Utf8Errors( utf8_before, block )
					utf8_incomplete = block.sub_saturated( last_may_be )
				endif
				utf8_before = block
				pos = pos + n
			wend
		endfunction

		private cold function refuse_utf8( readonly input as View( of Byte[] ) )
			var pos = 0
			while pos < input.size( )
				var lead = input[pos] as UInt8
				var length = 1
				if lead >= 240u8 then
					length = 4
				elseif lead >= 224u8 then
					length = 3
				elseif lead >= 192u8 then
					length = 2
				endif
				if pos + length > input.size( ) or not __IsValidUtf8( input.view( pos, length ) ) then
					break
				endif
				pos = pos + length
			wend
			throw std.json.ParseError( std.json.ParseReason.invalid_string, pos, "The text is not valid UTF-8" )
		endfunction

		' The bits of 64 bytes that start a token (AVX-512BW 64-byte path)
		private function classify64( block as std.simd.UInt8x64 ) as UInt64
			readonly var backslash_byte = std.simd.UInt8x64( 92u8 )
			var backslash = std.simd.bits( block = backslash_byte )
			var escaped_bits = escaped
			if backslash = 0u64 then
				escaped = 0u64
			else
				readonly var even = &H5555555555555555u64
				backslash = backslash & ( !escaped )
				readonly var follows = ( backslash << 1 ) | escaped
				readonly var odd_starts = backslash & ( !even ) & ( !follows )
				readonly var sum = odd_starts.add_overflowing( backslash )
				escaped = 0u64
				if sum.overflowed then
					escaped = 1u64
				endif
				escaped_bits = ( even ^ ( sum.value << 1 ) ) & follows
			endif

			readonly var quote_byte = std.simd.UInt8x64( 34u8 )
			readonly var quote = std.simd.bits( block = quote_byte ) & ( !escaped_bits )
			readonly var string_bits = std.simd.prefix_xor( quote ) ^ in_string
			in_string = 0u64
			if ( string_bits >> 63 ) <> 0u64 then
				in_string = !0u64
			endif

			readonly var white_table = std.simd.UInt8x16( 32u8, 100u8, 100u8, 100u8, 17u8, 100u8, 113u8, 2u8, 100u8, 9u8, 10u8, 112u8, 100u8, 13u8, 100u8, 100u8 )
			readonly var op_table = std.simd.UInt8x16( 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 58u8, 123u8, 44u8, 125u8, 0u8, 0u8 )
			readonly var space = std.simd.UInt8x64( 32u8 )
			readonly var white = std.simd.bits( std.simd.lookup16( white_table, block ) = block )
			readonly var op = std.simd.bits( std.simd.lookup16( op_table, block ) = ( block | space ) )
			readonly var scalar = !( op | white )
			readonly var plain = scalar & ( !quote )
			readonly var follows_scalar = ( plain << 1 ) | in_scalar
			in_scalar = plain >> 63
			return ( op | ( scalar & ( !follows_scalar ) ) ) & ( !( string_bits ^ quote ) )
		endfunction

		' The bits of 64 bytes that start a token (AVX2 / 32-byte fallback)
		private function classify( a as std.simd.UInt8x32, b as std.simd.UInt8x32 ) as UInt64
			readonly var backslash_byte = std.simd.UInt8x32( 92u8 )
			var backslash = std.simd.pack_bits( a = backslash_byte, b = backslash_byte )
			var escaped_bits = escaped
			if backslash = 0u64 then
				escaped = 0u64
			else
				' A \ escapes what follows it when it ends an odd number of them
				readonly var even = &H5555555555555555u64
				backslash = backslash & ( !escaped )
				readonly var follows = ( backslash << 1 ) | escaped
				readonly var odd_starts = backslash & ( !even ) & ( !follows )
				readonly var sum = odd_starts.add_overflowing( backslash )
				escaped = 0u64
				if sum.overflowed then
					escaped = 1u64
				endif
				escaped_bits = ( even ^ ( sum.value << 1 ) ) & follows
			endif

			readonly var quote_byte = std.simd.UInt8x32( 34u8 )
			readonly var quote = std.simd.pack_bits( a = quote_byte, b = quote_byte ) & ( !escaped_bits )
			readonly var string_bits = std.simd.prefix_xor( quote ) ^ in_string
			in_string = 0u64
			if ( string_bits >> 63 ) <> 0u64 then
				in_string = !0u64
			endif

			' Each table has the byte that its low 4 bits find, if that is one of
			' the class.  ops finds [ and ] as { and }, which they are less 32
			readonly var white_table = std.simd.UInt8x16( 32u8, 100u8, 100u8, 100u8, 17u8, 100u8, 113u8, 2u8, 100u8, 9u8, 10u8, 112u8, 100u8, 13u8, 100u8, 100u8 )
			readonly var op_table = std.simd.UInt8x16( 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 58u8, 123u8, 44u8, 125u8, 0u8, 0u8 )
			readonly var space = std.simd.UInt8x32( 32u8 )
			readonly var white = std.simd.pack_bits( std.simd.lookup16( white_table, a ) = a, std.simd.lookup16( white_table, b ) = b )
			readonly var op = std.simd.pack_bits( std.simd.lookup16( op_table, a ) = ( a | space ), std.simd.lookup16( op_table, b ) = ( b | space ) )
			readonly var scalar = !( op | white )
			readonly var plain = scalar & ( !quote )
			readonly var follows_scalar = ( plain << 1 ) | in_scalar
			in_scalar = plain >> 63
			return ( op | ( scalar & ( !follows_scalar ) ) ) & ( !( string_bits ^ quote ) )
		endfunction
	endclass
endnamespace
