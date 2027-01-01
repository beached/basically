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
		' Absolute token index of window[0]
		private var window_base = 0
		' The bytes from first up to indexed have their tokens in window
		private var first = 0
		private var indexed = 0
		' What is carried from one block to the next: whether the first byte is
		' escaped, all ones inside a string, and whether a number or literal goes on
		private var escaped = 0u64
		private var in_string = 0u64
		private var in_scalar = 0u64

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

		function ensure_n( readonly input as View( of Byte[] ), need as Int64 )
			if std.optimization.unlikely( count - current < need and indexed < input.size( ) ) then
				fill( input )
			endif
		endfunction

		' Where the token ahead entries on starts, or the size when the text has
		' no such token.  ahead is less than headroom
		function peek( ahead as Int64 ) as Int64
			return window[current + ahead] as Int64
		endfunction

		unsafe function __peek_unchecked( ahead as Int64 ) as Int64
			return std.__from_chars_fp.load_u32( std.sys.handle_of( window ), ( current + ahead ) * 4 ) as Int64
		endfunction

		' Moves over entries, and gives the token then at
		function advance( entries as Int64 ) as Int64
			current = current + entries
			return window[current] as Int64
		endfunction

		unsafe function __advance_unchecked( entries as Int64 ) as Int64
			current = current + entries
			return std.__from_chars_fp.load_u32( std.sys.handle_of( window ), current * 4 ) as Int64
		endfunction

		' Goes to the token that starts at from.  Indexing may only start at a
		' token, not in the middle of one
		function seek( readonly input as View( of Byte[] ), from as Int64 ) as Int64
			if from < first or from >= indexed then
				count = 0
				current = 0
				window_base = 0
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

		' Absolute token index of the current entry
		function token_position( ) as Int64
			return window_base + current
		endfunction

		' O(1) seek when hint still points to from in the current window
		unsafe function seek_hint( readonly input as View( of Byte[] ), from as Int64, hint as Int64 ) as Int64
			var idx = hint - window_base
			if std.optimization.likely( idx >= 0 and idx < count and ( std.__from_chars_fp.load_u32( std.sys.handle_of( window ), idx * 4 ) as Int64 ) = from ) then
				current = idx
				ensure( input )
				return from
			endif
			return seek( input, from )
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
				window_base = window_base + drop
				first = window[0] as Int64
			endif
			var local_count = count
			var local_indexed = indexed
			var local_escaped = escaped
			var local_in_string = in_string
			var local_in_scalar = in_scalar
			var input_size = input.size( )
			var win_view = window.mutable_view( )
			while local_indexed + 64 <= input_size and local_count + 64 <= capacity
				' Indexing is in bursts, and the hardware prefetcher falls behind
				std.optimization.prefetch( input, local_indexed + 2048 )
				var bits = 0u64
				when std.target.has( "avx512bw" ) then
					readonly var block = std.simd.UInt8x64( input, local_indexed )
					bits = std.optimization.inline( classify64_local( block, local_escaped, local_in_string, local_in_scalar ) )
				else
					readonly var a = std.simd.UInt8x32( input, local_indexed )
					readonly var b = std.simd.UInt8x32( input, local_indexed + 32 )
					bits = std.optimization.inline( classify_local( a, b, local_escaped, local_in_string, local_in_scalar ) )
				endwhen
				local_count = local_count + std.simd.flatten_bits( bits, local_indexed as UInt32, win_view, local_count )
				local_indexed = local_indexed + 64
			wend
			if local_indexed < input_size and local_count + 64 <= capacity then
				' The zeros that fill the block out are left out of what it gives
				var size = input_size - local_indexed
				var a = std.simd.load_partial( std.simd.UInt8x32, input, local_indexed, std.math.min( 32, size ) )
				var b = std.simd.UInt8x32( 0u8 )
				if size > 32 then
					b = std.simd.load_partial( std.simd.UInt8x32, input, local_indexed + 32, size - 32 )
				endif
				var bits = classify_local( a, b, local_escaped, local_in_string, local_in_scalar ) & ( ( 1u64 << size ) - 1u64 )
				local_count = local_count + std.simd.flatten_bits( bits, local_indexed as UInt32, win_view, local_count )
				local_indexed = local_indexed + size
			endif
			count = local_count
			indexed = local_indexed
			escaped = local_escaped
			in_string = local_in_string
			in_scalar = local_in_scalar
			if indexed >= input_size then
				for n = 0 to headroom
					win_view[count + n] = input_size as UInt32
				next
			endif
		endfunction

		' The bits of 64 bytes that start a token (AVX-512BW 64-byte path)
		private function classify64_local( block as std.simd.UInt8x64, esc as UInt64 mutable, in_str as UInt64 mutable, in_sc as UInt64 mutable ) as UInt64
			readonly var backslash_byte = std.simd.UInt8x64( 92u8 )
			var backslash = std.simd.bits( block = backslash_byte )
			var escaped_bits = esc
			if backslash = 0u64 then
				esc = 0u64
			else
				readonly var even = &H5555555555555555u64
				backslash = backslash & ( !esc )
				readonly var follows = ( backslash << 1 ) | esc
				readonly var odd_starts = backslash & ( !even ) & ( !follows )
				readonly var sum = odd_starts.add_overflowing( backslash )
				esc = 0u64
				if sum.overflowed then
					esc = 1u64
				endif
				escaped_bits = ( even ^ ( sum.value << 1 ) ) & follows
			endif

			readonly var quote_byte = std.simd.UInt8x64( 34u8 )
			readonly var quote = std.simd.bits( block = quote_byte ) & ( !escaped_bits )
			readonly var string_bits = std.simd.prefix_xor( quote ) ^ in_str
			in_str = 0u64
			if ( string_bits >> 63 ) <> 0u64 then
				in_str = !0u64
			endif

			readonly var white_table = std.simd.UInt8x16( 32u8, 100u8, 100u8, 100u8, 17u8, 100u8, 113u8, 2u8, 100u8, 9u8, 10u8, 112u8, 100u8, 13u8, 100u8, 100u8 )
			readonly var op_table = std.simd.UInt8x16( 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 0u8, 58u8, 123u8, 44u8, 125u8, 0u8, 0u8 )
			readonly var space = std.simd.UInt8x64( 32u8 )
			readonly var white = std.simd.bits( std.simd.lookup16( white_table, block ) = block )
			readonly var op = std.simd.bits( std.simd.lookup16( op_table, block ) = ( block | space ) )
			readonly var scalar = !( op | white )
			readonly var plain = scalar & ( !quote )
			readonly var follows_scalar = ( plain << 1 ) | in_sc
			in_sc = plain >> 63
			return ( op | ( scalar & ( !follows_scalar ) ) ) & ( !( string_bits ^ quote ) )
		endfunction

		' The bits of 64 bytes that start a token (AVX2 / 32-byte fallback)
		private function classify_local( a as std.simd.UInt8x32, b as std.simd.UInt8x32, esc as UInt64 mutable, in_str as UInt64 mutable, in_sc as UInt64 mutable ) as UInt64
			readonly var backslash_byte = std.simd.UInt8x32( 92u8 )
			var backslash = std.simd.pack_bits( a = backslash_byte, b = backslash_byte )
			var escaped_bits = esc
			if backslash = 0u64 then
				esc = 0u64
			else
				' A \ escapes what follows it when it ends an odd number of them
				readonly var even = &H5555555555555555u64
				backslash = backslash & ( !esc )
				readonly var follows = ( backslash << 1 ) | esc
				readonly var odd_starts = backslash & ( !even ) & ( !follows )
				readonly var sum = odd_starts.add_overflowing( backslash )
				esc = 0u64
				if sum.overflowed then
					esc = 1u64
				endif
				escaped_bits = ( even ^ ( sum.value << 1 ) ) & follows
			endif

			readonly var quote_byte = std.simd.UInt8x32( 34u8 )
			readonly var quote = std.simd.pack_bits( a = quote_byte, b = quote_byte ) & ( !escaped_bits )
			readonly var string_bits = std.simd.prefix_xor( quote ) ^ in_str
			in_str = 0u64
			if ( string_bits >> 63 ) <> 0u64 then
				in_str = !0u64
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
			readonly var follows_scalar = ( plain << 1 ) | in_sc
			in_sc = plain >> 63
			return ( op | ( scalar & ( !follows_scalar ) ) ) & ( !( string_bits ^ quote ) )
		endfunction
	endclass
endnamespace
