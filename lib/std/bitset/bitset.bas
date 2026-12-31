' PROVIDES: std.Bitset std.is_unsigned_integer std.DynamicBitset std.BitView std.MutableBitView
' import std.bitset: std.Bitset, std.DynamicBitset, std.BitView, std.MutableBitView

' ----------------------------------------------------------------------------
' Internal word-level bit kernel (operates on (data, bit_offset 0..7, bit_count))
' ----------------------------------------------------------------------------

function __BitMask64( count as Int64 ) as UInt64
	if count <= 0 then
		return 0u
	elseif count >= 64 then
		return !( 0u )
	endif
	return !( 0u ) >> ( 64 - count )
endfunction

unsafe function __BitLoadBytes( ptr as Handle, nbytes as Int64 ) as UInt64
	if nbytes = 8 then
		return std.bit_cast( UInt64, std.simd.UInt8x8( std.sys.view( UInt8, ptr, 8 ), 0 ) )
	endif
	var v = std.sys.view( UInt8, ptr, nbytes )
	var result = 0u
	for i = 0 to nbytes
		result = result | ( ( v[i] as UInt64 ) << ( i * 8 ) )
	next
	return result
endfunction

unsafe function __BitStoreBytes( ptr as Handle, nbytes as Int64, value as UInt64 )
	if nbytes = 8 then
		std.sys.store( ptr, value )
		return
	endif
	for i = 0 to nbytes
		std.sys.store( std.sys.offset( ptr, i ), UInt8.from_wrapped( value >> ( i * 8 ) ) )
	next
endfunction

unsafe function __BitGet( data as Handle, off as Int64, index as Int64 ) as Boolean
	var abs_bit = off + index
	var b = std.sys.view( UInt8, std.sys.offset( data, abs_bit >> 3 ), 1 )[0]
	return ( ( b >> ( abs_bit & 7 ) ) & ( 1 as UInt8 ) ) <> ( 0 as UInt8 )
endfunction

unsafe function __BitSet( data as Handle, off as Int64, index as Int64, value as Boolean )
	var abs_bit = off + index
	var p = std.sys.offset( data, abs_bit >> 3 )
	var b = std.sys.view( UInt8, p, 1 )[0]
	var mask = ( 1 as UInt8 ) << ( abs_bit & 7 )
	if value then
		std.sys.store( p, b | mask )
	else
		std.sys.store( p, b & !mask )
	endif
endfunction

unsafe function __BitReadWord( data as Handle, off as Int64, count as Int64, word_idx as Int64 ) as UInt64
	var byte_pos = word_idx * 8
	var remaining = std.math.min( 64, count - word_idx * 64 )
	var nbytes = ( off + remaining + 7 ) >> 3
	var w = 0u
	if nbytes <= 8 then
		w = __BitLoadBytes( std.sys.offset( data, byte_pos ), nbytes ) >> off
	else
		var lo = __BitLoadBytes( std.sys.offset( data, byte_pos ), 8 )
		var hi = std.sys.view( UInt8, std.sys.offset( data, byte_pos + 8 ), 1 )[0] as UInt64
		w = ( lo >> off ) | ( hi << ( 64 - off ) )
	endif
	if remaining < 64 then
		w = w & ( !( 0u ) >> ( 64 - remaining ) )
	endif
	return w
endfunction

unsafe function __BitWriteWord( data as Handle, off as Int64, count as Int64, word_idx as Int64, value as UInt64 )
	var byte_pos = word_idx * 8
	var remaining = std.math.min( 64, count - word_idx * 64 )
	if off = 0 and remaining = 64 then
		std.sys.store( std.sys.offset( data, byte_pos ), value )
		return
	endif
	var nbytes = ( off + remaining + 7 ) >> 3
	if nbytes <= 8 then
		var mask = ( !( 0u ) >> ( 64 - remaining ) ) << off
		var old_val = __BitLoadBytes( std.sys.offset( data, byte_pos ), nbytes )
		var merged = ( old_val & !mask ) | ( ( value << off ) & mask )
		__BitStoreBytes( std.sys.offset( data, byte_pos ), nbytes, merged )
	else
		var lo_mask = !( 0u ) << off
		var old_lo = __BitLoadBytes( std.sys.offset( data, byte_pos ), 8 )
		var new_lo = ( old_lo & !lo_mask ) | ( value << off )
		std.sys.store( std.sys.offset( data, byte_pos ), new_lo )
		var hi_bits = off + remaining - 64
		var hi_mask = UInt8.from_wrapped( ( 1u << hi_bits ) - 1u )
		var p_hi = std.sys.offset( data, byte_pos + 8 )
		var old_hi = std.sys.view( UInt8, p_hi, 1 )[0]
		var val_hi = UInt8.from_wrapped( value >> ( 64 - off ) )
		std.sys.store( p_hi, ( old_hi & !hi_mask ) | ( val_hi & hi_mask ) )
	endif
endfunction

unsafe function __BitCountOnes( data as Handle, off as Int64, count as Int64 ) as Int64
	var words = ( count + 63 ) >> 6
	var total = 0
	for i = 0 to words
		total = total + __BitReadWord( data, off, count, i ).count_ones( )
	next
	return total
endfunction

unsafe function __BitAny( data as Handle, off as Int64, count as Int64 ) as Boolean
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		if __BitReadWord( data, off, count, i ) <> 0u then
			return true
		endif
	next
	return false
endfunction

unsafe function __BitAll( data as Handle, off as Int64, count as Int64 ) as Boolean
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		var remaining = std.math.min( 64, count - i * 64 )
		if __BitReadWord( data, off, count, i ) <> __BitMask64( remaining ) then
			return false
		endif
	next
	return true
endfunction

unsafe function __BitFillRange( data as Handle, off as Int64, start as Int64, len as Int64, value as Boolean )
	if len <= 0 then
		return
	endif
	var abs_start = off + start
	var d = std.sys.offset( data, abs_start >> 3 )
	var sub_off = abs_start & 7
	var words = ( len + 63 ) >> 6
	var fill_word = 0u
	if value then
		fill_word = !( 0u )
	endif
	for i = 0 to words
		__BitWriteWord( d, sub_off, len, i, fill_word )
	next
endfunction

unsafe function __BitFlipAll( data as Handle, off as Int64, count as Int64 )
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		__BitWriteWord( data, off, count, i, !__BitReadWord( data, off, count, i ) )
	next
endfunction

unsafe function __BitGetFieldLE( data as Handle, off as Int64, total as Int64, first as Int64, count as Int64 ) as UInt64
	Pre( first >= 0 and count >= 1 and count <= 64 and count <= total - first, "bits out of range" )
	var abs_start = off + first
	var d = std.sys.offset( data, abs_start >> 3 )
	return __BitReadWord( d, abs_start & 7, count, 0 )
endfunction

unsafe function __BitSetFieldLE( data as Handle, off as Int64, total as Int64, first as Int64, count as Int64, value as UInt64 )
	Pre( first >= 0 and count >= 1 and count <= 64 and count <= total - first, "bits out of range" )
	Pre( value <= __BitMask64( count ), "value does not fit in the bits" )
	var abs_start = off + first
	var d = std.sys.offset( data, abs_start >> 3 )
	__BitWriteWord( d, abs_start & 7, count, 0, value )
endfunction

unsafe function __BitGetFieldBE( data as Handle, off as Int64, total as Int64, first as Int64, count as Int64 ) as UInt64
	var raw = __BitGetFieldLE( data, off, total, first, count )
	return raw.reverse_bits( ) >> ( 64 - count )
endfunction

unsafe function __BitSetFieldBE( data as Handle, off as Int64, total as Int64, first as Int64, count as Int64, value as UInt64 )
	Pre( first >= 0 and count >= 1 and count <= 64 and count <= total - first, "bits out of range" )
	Pre( value <= __BitMask64( count ), "value does not fit in the bits" )
	var rev = value.reverse_bits( ) >> ( 64 - count )
	var abs_start = off + first
	var d = std.sys.offset( data, abs_start >> 3 )
	__BitWriteWord( d, abs_start & 7, count, 0, rev )
endfunction

unsafe function __BitFindFirst( data as Handle, off as Int64, count as Int64, wanted as Boolean, start as Int64 ) as Optional( of Int64 )
	Pre( start >= 0 and start <= count, "start out of range" )
	if start = count then
		return Optional( of Int64 )( )
	endif
	var rem_count = count - start
	var abs_start = off + start
	var d = std.sys.offset( data, abs_start >> 3 )
	var sub_off = abs_start & 7
	var words = ( rem_count + 63 ) >> 6
	for i = 0 to words
		var w = __BitReadWord( d, sub_off, rem_count, i )
		if not wanted then
			var remaining = std.math.min( 64, rem_count - i * 64 )
			w = ( !w ) & __BitMask64( remaining )
		endif
		if w <> 0u then
			return std.some( start + i * 64 + w.count_trailing_zeros( ) )
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __BitFindLast( data as Handle, off as Int64, count as Int64, wanted as Boolean ) as Optional( of Int64 )
	if count = 0 then
		return Optional( of Int64 )( )
	endif
	var words = ( count + 63 ) >> 6
	for i = words - 1 to -1 step -1
		var w = __BitReadWord( data, off, count, i )
		if not wanted then
			var remaining = std.math.min( 64, count - i * 64 )
			w = ( !w ) & __BitMask64( remaining )
		endif
		if w <> 0u then
			return std.some( i * 64 + ( 63 - w.count_leading_zeros( ) ) )
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __BitCountTrailing( data as Handle, off as Int64, count as Int64, bit_val as Boolean ) as Int64
	var found = __BitFindFirst( data, off, count, not bit_val, 0 )
	return found.value_or( count )
endfunction

unsafe function __BitCountLeading( data as Handle, off as Int64, count as Int64, bit_val as Boolean ) as Int64
	var found = __BitFindLast( data, off, count, not bit_val )
	if not found.has_value( ) then
		return count
	endif
	return count - 1 - found.value( )
endfunction

unsafe function __BitFindRun( data as Handle, off as Int64, count as Int64, length as Int64, wanted as Boolean, start as Int64 ) as Optional( of Int64 )
	Pre( length >= 0, "run length is negative" )
	Pre( start >= 0 and start <= count, "start out of range" )
	if length = 0 then
		return std.some( start )
	endif
	if length > count - start then
		return Optional( of Int64 )( )
	endif
	var run_start = -1
	var run_len = 0
	var rem_count = count - start
	var abs_start = off + start
	var d = std.sys.offset( data, abs_start >> 3 )
	var sub_off = abs_start & 7
	var words = ( rem_count + 63 ) >> 6
	for i = 0 to words
		var remaining = std.math.min( 64, rem_count - i * 64 )
		var w = __BitReadWord( d, sub_off, rem_count, i )
		if not wanted then
			w = ( !w ) & __BitMask64( remaining )
		endif
		var base_idx = start + i * 64
		if w = 0u then
			run_len = 0
			run_start = -1
		elseif w = __BitMask64( remaining ) then
			if run_len = 0 then
				run_start = base_idx
			endif
			run_len = run_len + remaining
			if run_len >= length then
				return std.some( run_start )
			endif
		else
			var bit_pos = 0
			while bit_pos < remaining
				var shifted = w >> bit_pos
				if ( shifted & 1u ) = 1u then
					var ones = ( !shifted ).count_trailing_zeros( )
					if ones > remaining - bit_pos then
						ones = remaining - bit_pos
					endif
					if run_len = 0 then
						run_start = base_idx + bit_pos
					endif
					run_len = run_len + ones
					if run_len >= length then
						return std.some( run_start )
					endif
					bit_pos = bit_pos + ones
				else
					run_len = 0
					run_start = -1
					if shifted = 0u then
						break
					endif
					var zeros = shifted.count_trailing_zeros( )
					bit_pos = bit_pos + zeros
				endif
			wend
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __BitCompare( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Int32
	var min_bits = std.math.min( c1, c2 )
	var words = ( min_bits + 63 ) >> 6
	for i = 0 to words
		var w1 = __BitReadWord( d1, o1, min_bits, i )
		var w2 = __BitReadWord( d2, o2, min_bits, i )
		if w1 <> w2 then
			var diff = ( w1 ^ w2 ).count_trailing_zeros( )
			if ( ( w1 >> diff ) & 1u ) <> 0u then
				return 1 as Int32
			else
				return -1 as Int32
			endif
		endif
	next
	if c1 < c2 then
		return -1 as Int32
	elseif c1 > c2 then
		return 1 as Int32
	endif
	return 0 as Int32
endfunction

unsafe function __BitEqual( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Boolean
	if c1 <> c2 then
		return false
	endif
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		if __BitReadWord( d1, o1, c1, i ) <> __BitReadWord( d2, o2, c2, i ) then
			return false
		endif
	next
	return true
endfunction

unsafe function __BitMismatch( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Optional( of Int64 )
	var min_bits = std.math.min( c1, c2 )
	var words = ( min_bits + 63 ) >> 6
	for i = 0 to words
		var w1 = __BitReadWord( d1, o1, min_bits, i )
		var w2 = __BitReadWord( d2, o2, min_bits, i )
		if w1 <> w2 then
			return std.some( i * 64 + ( w1 ^ w2 ).count_trailing_zeros( ) )
		endif
	next
	if c1 <> c2 then
		return std.some( min_bits )
	endif
	return Optional( of Int64 )( )
endfunction

unsafe function __BitHash( data as Handle, off as Int64, count as Int64 ) as UInt64
	var h = std.hash( count )
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		h = std.hash( h, __BitReadWord( data, off, count, i ) )
	next
	return h
endfunction

unsafe function __BitToString( data as Handle, off as Int64, count as Int64 ) as String
	var text = Char8[count]
	for i = 0 to count
		if __BitGet( data, off, i ) then
			text[i] = 49 as Char8
		else
			text[i] = 48 as Char8
		endif
	next
	return String( text )
endfunction

unsafe function __BitIsSubsetOf( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Boolean
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		var w1 = __BitReadWord( d1, o1, c1, i )
		var w2 = __BitReadWord( d2, o2, c2, i )
		if ( w1 & !w2 ) <> 0u then
			return false
		endif
	next
	return true
endfunction

unsafe function __BitIsProperSubsetOf( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Boolean
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	var strictly_smaller = false
	for i = 0 to words
		var w1 = __BitReadWord( d1, o1, c1, i )
		var w2 = __BitReadWord( d2, o2, c2, i )
		if ( w1 & !w2 ) <> 0u then
			return false
		endif
		if w1 <> w2 then
			strictly_smaller = true
		endif
	next
	return strictly_smaller
endfunction

unsafe function __BitIntersects( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Boolean
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		if ( __BitReadWord( d1, o1, c1, i ) & __BitReadWord( d2, o2, c2, i ) ) <> 0u then
			return true
		endif
	next
	return false
endfunction

unsafe function __BitCountAnd( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Int64
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	var total = 0
	for i = 0 to words
		total = total + ( __BitReadWord( d1, o1, c1, i ) & __BitReadWord( d2, o2, c2, i ) ).count_ones( )
	next
	return total
endfunction

unsafe function __BitCountOr( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Int64
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	var total = 0
	for i = 0 to words
		total = total + ( __BitReadWord( d1, o1, c1, i ) | __BitReadWord( d2, o2, c2, i ) ).count_ones( )
	next
	return total
endfunction

unsafe function __BitCountXor( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Int64
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	var total = 0
	for i = 0 to words
		total = total + ( __BitReadWord( d1, o1, c1, i ) ^ __BitReadWord( d2, o2, c2, i ) ).count_ones( )
	next
	return total
endfunction

unsafe function __BitCountAndNot( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 ) as Int64
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	var total = 0
	for i = 0 to words
		total = total + ( __BitReadWord( d1, o1, c1, i ) & !__BitReadWord( d2, o2, c2, i ) ).count_ones( )
	next
	return total
endfunction

function __BitSelectOneInWord( x as UInt64, k as Int64 ) as Int64
	var v = x
	var remaining = k
	var pos = 0
	var c = ( v & &HFFFFFFFFu ).count_ones( )
	if remaining >= c then
		remaining = remaining - c
		v = v >> 32
		pos = pos + 32
	endif
	c = ( v & &HFFFFu ).count_ones( )
	if remaining >= c then
		remaining = remaining - c
		v = v >> 16
		pos = pos + 16
	endif
	c = ( v & &HFFu ).count_ones( )
	if remaining >= c then
		remaining = remaining - c
		v = v >> 8
		pos = pos + 8
	endif
	c = ( v & &HFu ).count_ones( )
	if remaining >= c then
		remaining = remaining - c
		v = v >> 4
		pos = pos + 4
	endif
	c = ( v & &H3u ).count_ones( )
	if remaining >= c then
		remaining = remaining - c
		v = v >> 2
		pos = pos + 2
	endif
	c = ( v & 1u ).count_ones( )
	if remaining >= c then
		pos = pos + 1
	endif
	return pos
endfunction

unsafe function __BitRank( data as Handle, off as Int64, count as Int64, pos as Int64, wanted as Boolean ) as Int64
	Pre( pos >= 0 and pos <= count, "rank position out of range" )
	var ones = __BitCountOnes( data, off, pos )
	if wanted then
		return ones
	endif
	return pos - ones
endfunction

unsafe function __BitSelect( data as Handle, off as Int64, count as Int64, k as Int64, wanted as Boolean ) as Optional( of Int64 )
	Pre( k >= 0, "select index is negative" )
	var rem_k = k
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		var remaining = std.math.min( 64, count - i * 64 )
		var w = __BitReadWord( data, off, count, i )
		if not wanted then
			w = ( !w ) & __BitMask64( remaining )
		endif
		var pop = w.count_ones( )
		if rem_k < pop then
			return std.some( i * 64 + __BitSelectOneInWord( w, rem_k ) )
		endif
		rem_k = rem_k - pop
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __BitFindPattern( data as Handle, off as Int64, count as Int64, pdata as Handle, poff as Int64, pcount as Int64, start as Int64 ) as Optional( of Int64 )
	Pre( start >= 0 and start <= count, "start out of range" )
	if pcount = 0 then
		return std.some( start )
	endif
	if pcount > count - start then
		return Optional( of Int64 )( )
	endif
	var first_bit = __BitGet( pdata, poff, 0 )
	var pwords = ( pcount + 63 ) >> 6
	var p0 = __BitReadWord( pdata, poff, pcount, 0 )
	var last_pos = count - pcount
	var pos = start
	while pos <= last_pos
		var found = __BitFindFirst( data, off, last_pos + 1, first_bit, pos )
		if not found.has_value( ) then
			return Optional( of Int64 )( )
		endif
		var cand = found.value( )
		var abs_cand = off + cand
		var cd = std.sys.offset( data, abs_cand >> 3 )
		var co = abs_cand & 7
		if __BitReadWord( cd, co, pcount, 0 ) = p0 then
			var matched = true
			for wi = 1 to pwords
				if __BitReadWord( cd, co, pcount, wi ) <> __BitReadWord( pdata, poff, pcount, wi ) then
					matched = false
					break
				endif
			next
			if matched then
				return std.some( cand )
			endif
		endif
		pos = cand + 1
	wend
	return Optional( of Int64 )( )
endfunction

unsafe function __BitCopyForward( dst as Handle, doff as Int64, src as Handle, soff as Int64, count as Int64 )
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		var w = __BitReadWord( src, soff, count, i )
		__BitWriteWord( dst, doff, count, i, w )
	next
endfunction

unsafe function __BitCopyBackward( dst as Handle, doff as Int64, src as Handle, soff as Int64, count as Int64 )
	var words = ( count + 63 ) >> 6
	for i = words - 1 to -1 step -1
		var w = __BitReadWord( src, soff, count, i )
		__BitWriteWord( dst, doff, count, i, w )
	next
endfunction

unsafe function __BitSwapRanges( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 )
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		var w1 = __BitReadWord( d1, o1, c1, i )
		var w2 = __BitReadWord( d2, o2, c2, i )
		__BitWriteWord( d1, o1, c1, i, w2 )
		__BitWriteWord( d2, o2, c2, i, w1 )
	next
endfunction

unsafe function __BitAndWith( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 )
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		__BitWriteWord( d1, o1, c1, i, __BitReadWord( d1, o1, c1, i ) & __BitReadWord( d2, o2, c2, i ) )
	next
endfunction

unsafe function __BitOrWith( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 )
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		__BitWriteWord( d1, o1, c1, i, __BitReadWord( d1, o1, c1, i ) | __BitReadWord( d2, o2, c2, i ) )
	next
endfunction

unsafe function __BitXorWith( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 )
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		__BitWriteWord( d1, o1, c1, i, __BitReadWord( d1, o1, c1, i ) ^ __BitReadWord( d2, o2, c2, i ) )
	next
endfunction

unsafe function __BitAndNotWith( d1 as Handle, o1 as Int64, c1 as Int64, d2 as Handle, o2 as Int64, c2 as Int64 )
	Pre( c1 = c2, "bit sizes do not match" )
	var words = ( c1 + 63 ) >> 6
	for i = 0 to words
		__BitWriteWord( d1, o1, c1, i, __BitReadWord( d1, o1, c1, i ) & !__BitReadWord( d2, o2, c2, i ) )
	next
endfunction

unsafe function __BitReverseRange( data as Handle, off as Int64, start as Int64, len as Int64 )
	if len <= 1 then
		return
	endif
	var left = 0
	var right = len
	while right - left >= 128
		var abs_l = off + start + left
		var dl = std.sys.offset( data, abs_l >> 3 )
		var ol = abs_l & 7
		var abs_r = off + start + right - 64
		var dr = std.sys.offset( data, abs_r >> 3 )
		var or_ = abs_r & 7
		var wl = __BitReadWord( dl, ol, 64, 0 ).reverse_bits( )
		var wr = __BitReadWord( dr, or_, 64, 0 ).reverse_bits( )
		__BitWriteWord( dl, ol, 64, 0, wr )
		__BitWriteWord( dr, or_, 64, 0, wl )
		left = left + 64
		right = right - 64
	wend
	var mid_len = right - left
	if mid_len > 1 then
		var abs_l = off + start + left
		var dl = std.sys.offset( data, abs_l >> 3 )
		var ol = abs_l & 7
		if mid_len <= 64 then
			var w = __BitReadWord( dl, ol, mid_len, 0 ).reverse_bits( ) >> ( 64 - mid_len )
			__BitWriteWord( dl, ol, mid_len, 0, w )
		else
			var half = mid_len / 2
			var abs_r = off + start + right - half
			var dr = std.sys.offset( data, abs_r >> 3 )
			var or_ = abs_r & 7
			var wl = __BitReadWord( dl, ol, half, 0 ).reverse_bits( ) >> ( 64 - half )
			var wr = __BitReadWord( dr, or_, half, 0 ).reverse_bits( ) >> ( 64 - half )
			__BitWriteWord( dl, ol, half, 0, wr )
			__BitWriteWord( dr, or_, half, 0, wl )
		endif
	endif
endfunction

unsafe function __BitShiftLeft( data as Handle, off as Int64, count as Int64, n as Int64 )
	Pre( n >= 0, "shift count is negative" )
	if count = 0 or n = 0 then
		return
	endif
	if n >= count then
		__BitFillRange( data, off, 0, count, false )
		return
	endif
	var move_len = count - n
	var abs_dst = off + n
	__BitCopyBackward( std.sys.offset( data, abs_dst >> 3 ), abs_dst & 7, data, off, move_len )
	__BitFillRange( data, off, 0, n, false )
endfunction

unsafe function __BitShiftRight( data as Handle, off as Int64, count as Int64, n as Int64 )
	Pre( n >= 0, "shift count is negative" )
	if count = 0 or n = 0 then
		return
	endif
	if n >= count then
		__BitFillRange( data, off, 0, count, false )
		return
	endif
	var move_len = count - n
	var abs_src = off + n
	__BitCopyForward( data, off, std.sys.offset( data, abs_src >> 3 ), abs_src & 7, move_len )
	__BitFillRange( data, off, move_len, n, false )
endfunction

unsafe function __BitRotateLeft( data as Handle, off as Int64, count as Int64, n as Int64 )
	Pre( n >= 0, "rotate count is negative" )
	if count <= 1 then
		return
	endif
	var k = n % count
	if k = 0 then
		return
	endif
	' Bit i moves to (i + k) % count: reverse [0, count-k), reverse [count-k, count), reverse [0, count)
	var split = count - k
	__BitReverseRange( data, off, 0, split )
	__BitReverseRange( data, off, split, k )
	__BitReverseRange( data, off, 0, count )
endfunction

unsafe function __BitRotateRight( data as Handle, off as Int64, count as Int64, n as Int64 )
	Pre( n >= 0, "rotate count is negative" )
	if count <= 1 then
		return
	endif
	var k = n % count
	if k = 0 then
		return
	endif
	' Bit i moves to (i - k + count) % count: reverse [0, k), reverse [k, count), reverse [0, count)
	__BitReverseRange( data, off, 0, k )
	__BitReverseRange( data, off, k, count - k )
	__BitReverseRange( data, off, 0, count )
endfunction

unsafe function __BitNextCombination( data as Handle, off as Int64, count as Int64 ) as Boolean
	if count = 0 then
		return false
	endif
	var first_one = __BitFindFirst( data, off, count, true, 0 )
	if not first_one.has_value( ) then
		return false
	endif
	var lo = first_one.value( )
	var zero_after = __BitFindFirst( data, off, count, false, lo )
	if not zero_after.has_value( ) then
		var ones_count = count - lo
		__BitFillRange( data, off, 0, ones_count, true )
		__BitFillRange( data, off, ones_count, count - ones_count, false )
		return false
	endif
	var zpos = zero_after.value( )
	var block_ones = zpos - lo
	__BitSet( data, off, zpos, true )
	__BitFillRange( data, off, 0, block_ones - 1, true )
	__BitFillRange( data, off, block_ones - 1, zpos - ( block_ones - 1 ), false )
	return true
endfunction

unsafe function __BitReverseBytes( data as Handle, off as Int64, count as Int64 )
	Pre( ( count & 7 ) = 0, "reverse_bytes requires a multiple of 8 bits" )
	var nbytes = count >> 3
	if nbytes <= 1 then
		return
	endif
	var left = 0
	var right = nbytes - 1
	while left < right
		var bl = __BitGetFieldLE( data, off, count, left * 8, 8 )
		var br = __BitGetFieldLE( data, off, count, right * 8, 8 )
		__BitSetFieldLE( data, off, count, left * 8, 8, br )
		__BitSetFieldLE( data, off, count, right * 8, 8, bl )
		left = left + 1
		right = right - 1
	wend
endfunction

unsafe function __BitReverseBitsInBytes( data as Handle, off as Int64, count as Int64 )
	Pre( ( count & 7 ) = 0, "reverse_bits_in_bytes requires a multiple of 8 bits" )
	var words = ( count + 63 ) >> 6
	for i = 0 to words
		var remaining = std.math.min( 64, count - i * 64 )
		var w = __BitReadWord( data, off, count, i )
		var rev = w.reverse_bits( ).swap_bytes( )
		__BitWriteWord( data, off, count, i, rev )
	next
endfunction

function __EachBitCallback( F as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( F )( 0 as Int64 ) )
endfunction

namespace std
	function is_unsigned_integer( T as Type const ) as Boolean
		return T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
	endfunction

	' The bits of a T, where bit 0 is the lowest, as Booleans or as groups of
	' neighbouring bits that hold a number.  It is the size of a T
	class Bitset( of T ) where std.is_unsigned_integer( T )
		private var word = 0 as T

		function Bitset( )
		endfunction

		function Bitset( readonly bits as T )
			word = bits
		endfunction

		function bits( ) as T
			return word
		endfunction

		' How many bits there are
		function size( ) as Int64
			return std.refl.bits( T )
		endfunction

		operator []( index as Int64 ) as Boolean
			Pre( index >= 0 and index < size( ), "bits out of range" )
			return ( ( word >> index ) & ( 1 as T ) ) <> ( 0 as T )
		endoperator

		operator []=( index as Int64, value as Boolean )
			Pre( index >= 0 and index < size( ), "bits out of range" )
			if value then
				word = word | ( ( 1 as T ) << index )
			else
				word = word & !( ( 1 as T ) << index )
			endif
		endoperator

		' Sets the bits at some positions, such as set_bits( 1, 2, 4 )
		function set_bits( ...positions as Int64 )
			foreach position in positions
				self[position] = true
			next
		endfunction

		' The number in the count bits that start at bit first
		function get_field( first as Int64, count as Int64 ) as T
			Pre( first >= 0 and count >= 1 and count <= size( ) - first, "bits out of range" )
			return ( word >> first ) & __mask( count )
		endfunction

		' Puts a number in the count bits that start at bit first.  One that does
		' not fit in them is a precondition violation
		function set_field( first as Int64, count as Int64, readonly value as T )
			Pre( first >= 0 and count >= 1 and count <= size( ) - first, "bits out of range" )
			Pre( value <= __mask( count ), "value does not fit in the bits" )
			word = ( word & !( __mask( count ) << first ) ) | ( value << first )
		endfunction

		' How many bits are set
		unsafe function count( ) as Int64
			if std.refl.bits( T ) > 64 then
				return ( __PopCount( ( word >> ( std.refl.bits( T ) - 64 ) ) as UInt64 ) + __PopCount( ( word & __mask( 64 ) ) as UInt64 ) ) as Int64
			else
				return __PopCount( word as UInt64 ) as Int64
			endif
		endfunction

		function any( ) as Boolean
			return word <> ( 0 as T )
		endfunction

		function none( ) as Boolean
			return word = ( 0 as T )
		endfunction

		function all( ) as Boolean
			return word = !( 0 as T )
		endfunction

		function clear( )
			Post( none( ) )
			word = 0 as T
		endfunction

		' Every bit as 0 or 1, the highest first, as binary numbers are written
		operator as String
			var text as Char8[]
			for i = 1 to const size( ) + 1
				if self[size( ) - i] then
					text.append( 49 as Char8 )
				else
					text.append( 48 as Char8 )
				endif
			next
			return String( text )
		endoperator

		private function __mask( count as Int64 ) as T
			return !( 0 as T ) >> ( std.refl.bits( T ) - count )
		endfunction
	endclass

	' ------------------------------------------------------------------------
	' std.BitView: non-escaping read-only view of a contiguous range of bits
	' ------------------------------------------------------------------------
	class BitView
		private var __data as Handle
		private var __bit_offset = 0 as Int64
		private var __bit_count = 0 as Int64

		function BitView( )
		endfunction

		private unsafe function BitView( data as Handle, bit_offset as Int64, bit_count as Int64 )
			__data = data
			__bit_offset = bit_offset
			__bit_count = bit_count
		endfunction

		unsafe function __Data( ) as Handle
			return __data
		endfunction

		function __BitOffset( ) as Int64
			return __bit_offset
		endfunction

		function size( ) as Int64
			return __bit_count
		endfunction

		function is_empty( ) as Boolean
			return __bit_count = 0
		endfunction

		unsafe operator []( index as Int64 ) as Boolean
			Pre( index >= 0 and index < __bit_count, "BitView index out of range" )
			return __BitGet( __data, __bit_offset, index )
		endoperator

		function front( ) as Boolean
			Pre( __bit_count > 0, "BitView is empty" )
			return self[0]
		endfunction

		function back( ) as Boolean
			Pre( __bit_count > 0, "BitView is empty" )
			return self[__bit_count - 1]
		endfunction

		unsafe function sub_view( pos as Int64 = 0 ) as std.BitView
			Pre( pos >= 0 and pos <= __bit_count, "BitView sub_view pos {} out of range for size {}", pos, __bit_count )
			var remaining = __bit_count - pos
			if remaining = 0 then
				return std.BitView( )
			endif
			var abs_bit = __bit_offset + pos
			return std.BitView( std.sys.offset( __data, abs_bit >> 3 ), abs_bit & 7, remaining )
		endfunction

		unsafe function sub_view( pos as Int64, count as Int64 ) as std.BitView
			Pre( pos >= 0 and pos <= __bit_count, "BitView sub_view pos {} out of range for size {}", pos, __bit_count )
			Pre( count >= 0 and count <= __bit_count - pos, "BitView sub_view count out of range" )
			if count = 0 then
				return std.BitView( )
			endif
			var abs_bit = __bit_offset + pos
			return std.BitView( std.sys.offset( __data, abs_bit >> 3 ), abs_bit & 7, count )
		endfunction

		unsafe function remove_prefix( n as Int64 = 1 )
			Pre( n >= 0 and n <= __bit_count, "BitView remove_prefix count out of range" )
			if n = __bit_count then
				__bit_count = 0
				__bit_offset = 0
			elseif n > 0 then
				var abs_bit = __bit_offset + n
				__data = std.sys.offset( __data, abs_bit >> 3 )
				__bit_offset = abs_bit & 7
				__bit_count = __bit_count - n
			endif
		endfunction

		function remove_suffix( n as Int64 = 1 )
			Pre( n >= 0 and n <= __bit_count, "BitView remove_suffix count out of range" )
			__bit_count = __bit_count - n
			if __bit_count = 0 then
				__bit_offset = 0
			endif
		endfunction

		function pop_front( ) as Boolean
			Pre( __bit_count > 0, "BitView is empty" )
			var val = self[0]
			remove_prefix( 1 )
			return val
		endfunction

		function pop_back( ) as Boolean
			Pre( __bit_count > 0, "BitView is empty" )
			var val = self[__bit_count - 1]
			remove_suffix( 1 )
			return val
		endfunction

		unsafe function get_field( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function get_field_le( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function get_field_be( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldBE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function count( ) as Int64
			return __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_ones( ) as Int64
			return __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_zeros( ) as Int64
			return __bit_count - __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function any( ) as Boolean
			return __BitAny( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function none( ) as Boolean
			return not __BitAny( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function all( ) as Boolean
			return __BitAll( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_leading_zeros( ) as Int64
			return __BitCountLeading( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function count_leading_ones( ) as Int64
			return __BitCountLeading( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function count_trailing_zeros( ) as Int64
			return __BitCountTrailing( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function count_trailing_ones( ) as Int64
			return __BitCountTrailing( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function find_first_one( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( __data, __bit_offset, __bit_count, true, start )
		endfunction

		unsafe function find_first_zero( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( __data, __bit_offset, __bit_count, false, start )
		endfunction

		unsafe function find_last_one( ) as Optional( of Int64 )
			return __BitFindLast( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function find_last_zero( ) as Optional( of Int64 )
			return __BitFindLast( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function find_run_of_ones( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( __data, __bit_offset, __bit_count, length, true, start )
		endfunction

		unsafe function find_run_of_zeros( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( __data, __bit_offset, __bit_count, length, false, start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.BitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.MutableBitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.DynamicBitset, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), 0, pattern.size( ), start )
		endfunction

		unsafe function each_one( of F )( work as F ) where __EachBitCallback( F )
			var words = ( __bit_count + 63 ) >> 6
			for i = 0 to words
				var w = __BitReadWord( __data, __bit_offset, __bit_count, i )
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		unsafe function each_zero( of F )( work as F ) where __EachBitCallback( F )
			var words = ( __bit_count + 63 ) >> 6
			for i = 0 to words
				var remaining = std.math.min( 64, __bit_count - i * 64 )
				var w = ( !__BitReadWord( __data, __bit_offset, __bit_count, i ) ) & __BitMask64( remaining )
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		unsafe function rank_ones( pos as Int64 ) as Int64
			return __BitRank( __data, __bit_offset, __bit_count, pos, true )
		endfunction

		unsafe function rank_zeros( pos as Int64 ) as Int64
			return __BitRank( __data, __bit_offset, __bit_count, pos, false )
		endfunction

		unsafe function select_one( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( __data, __bit_offset, __bit_count, k, true )
		endfunction

		unsafe function select_zero( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( __data, __bit_offset, __bit_count, k, false )
		endfunction

		unsafe function is_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_superset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function is_superset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function is_superset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), 0, other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function intersects( readonly other as std.BitView ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.MutableBitView ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.DynamicBitset ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		function is_disjoint( readonly other as std.BitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.MutableBitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.DynamicBitset ) as Boolean
			return not intersects( other )
		endfunction

		unsafe function hamming_distance( readonly other as std.BitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.BitView ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.MutableBitView ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.BitView ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.MutableBitView ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.DynamicBitset ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.BitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.BitView ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.MutableBitView ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.BitView ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.MutableBitView ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.DynamicBitset ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.BitView ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.MutableBitView ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.DynamicBitset ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function hash( ) as UInt64
			return __BitHash( __data, __bit_offset, __bit_count )
		endfunction

		unsafe operator as String
			return __BitToString( __data, __bit_offset, __bit_count )
		endoperator
	endclass

	' ------------------------------------------------------------------------
	' std.MutableBitView: non-escaping writable view of a contiguous bit range
	' ------------------------------------------------------------------------
	class MutableBitView
		private var __data as Handle
		private var __bit_offset = 0 as Int64
		private var __bit_count = 0 as Int64

		function MutableBitView( )
		endfunction

		private unsafe function MutableBitView( data as Handle, bit_offset as Int64, bit_count as Int64 )
			__data = data
			__bit_offset = bit_offset
			__bit_count = bit_count
		endfunction

		unsafe function __Data( ) as Handle
			return __data
		endfunction

		function __BitOffset( ) as Int64
			return __bit_offset
		endfunction

		function size( ) as Int64
			return __bit_count
		endfunction

		function is_empty( ) as Boolean
			return __bit_count = 0
		endfunction

		unsafe operator []( index as Int64 ) as Boolean
			Pre( index >= 0 and index < __bit_count, "MutableBitView index out of range" )
			return __BitGet( __data, __bit_offset, index )
		endoperator

		unsafe operator []=( index as Int64, value as Boolean )
			Pre( index >= 0 and index < __bit_count, "MutableBitView index out of range" )
			__BitSet( __data, __bit_offset, index, value )
		endoperator

		function front( ) as Boolean
			Pre( __bit_count > 0, "MutableBitView is empty" )
			return self[0]
		endfunction

		function back( ) as Boolean
			Pre( __bit_count > 0, "MutableBitView is empty" )
			return self[__bit_count - 1]
		endfunction

		unsafe function sub_view( pos as Int64 = 0 ) as std.MutableBitView
			Pre( pos >= 0 and pos <= __bit_count, "MutableBitView sub_view pos {} out of range for size {}", pos, __bit_count )
			var remaining = __bit_count - pos
			if remaining = 0 then
				return std.MutableBitView( )
			endif
			var abs_bit = __bit_offset + pos
			return std.MutableBitView( std.sys.offset( __data, abs_bit >> 3 ), abs_bit & 7, remaining )
		endfunction

		unsafe function sub_view( pos as Int64, count as Int64 ) as std.MutableBitView
			Pre( pos >= 0 and pos <= __bit_count, "MutableBitView sub_view pos {} out of range for size {}", pos, __bit_count )
			Pre( count >= 0 and count <= __bit_count - pos, "MutableBitView sub_view count out of range" )
			if count = 0 then
				return std.MutableBitView( )
			endif
			var abs_bit = __bit_offset + pos
			return std.MutableBitView( std.sys.offset( __data, abs_bit >> 3 ), abs_bit & 7, count )
		endfunction

		unsafe function remove_prefix( n as Int64 = 1 )
			Pre( n >= 0 and n <= __bit_count, "MutableBitView remove_prefix count out of range" )
			if n = __bit_count then
				__bit_count = 0
				__bit_offset = 0
			elseif n > 0 then
				var abs_bit = __bit_offset + n
				__data = std.sys.offset( __data, abs_bit >> 3 )
				__bit_offset = abs_bit & 7
				__bit_count = __bit_count - n
			endif
		endfunction

		function remove_suffix( n as Int64 = 1 )
			Pre( n >= 0 and n <= __bit_count, "MutableBitView remove_suffix count out of range" )
			__bit_count = __bit_count - n
			if __bit_count = 0 then
				__bit_offset = 0
			endif
		endfunction

		function pop_front( ) as Boolean
			Pre( __bit_count > 0, "MutableBitView is empty" )
			var val = self[0]
			remove_prefix( 1 )
			return val
		endfunction

		function pop_back( ) as Boolean
			Pre( __bit_count > 0, "MutableBitView is empty" )
			var val = self[__bit_count - 1]
			remove_suffix( 1 )
			return val
		endfunction

		' Single-bit and bulk mutations
		function set( index as Int64 )
			self[index] = true
		endfunction

		function reset( index as Int64 )
			self[index] = false
		endfunction

		function flip( index as Int64 )
			self[index] = not self[index]
		endfunction

		function set_bits( ...positions as Int64 )
			foreach position in positions
				self[position] = true
			next
		endfunction

		unsafe function set( )
			__BitFillRange( __data, __bit_offset, 0, __bit_count, true )
		endfunction

		unsafe function reset( )
			__BitFillRange( __data, __bit_offset, 0, __bit_count, false )
		endfunction

		unsafe function fill( value as Boolean )
			__BitFillRange( __data, __bit_offset, 0, __bit_count, value )
		endfunction

		unsafe function flip( )
			__BitFlipAll( __data, __bit_offset, __bit_count )
		endfunction

		' Bitfields & endianness
		unsafe function get_field( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function get_field_le( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function get_field_be( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldBE( __data, __bit_offset, __bit_count, first, count )
		endfunction

		unsafe function set_field( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldLE( __data, __bit_offset, __bit_count, first, count, value )
		endfunction

		unsafe function set_field_le( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldLE( __data, __bit_offset, __bit_count, first, count, value )
		endfunction

		unsafe function set_field_be( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldBE( __data, __bit_offset, __bit_count, first, count, value )
		endfunction

		unsafe function reverse_bytes( )
			__BitReverseBytes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function reverse_bits_in_bytes( )
			__BitReverseBitsInBytes( __data, __bit_offset, __bit_count )
		endfunction

		' In-place bitwise operations
		unsafe function and_with( readonly other as std.BitView )
			__BitAndWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_with( readonly other as std.MutableBitView )
			__BitAndWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_with( readonly other as std.DynamicBitset )
			__BitAndWith( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function or_with( readonly other as std.BitView )
			__BitOrWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function or_with( readonly other as std.MutableBitView )
			__BitOrWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function or_with( readonly other as std.DynamicBitset )
			__BitOrWith( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function xor_with( readonly other as std.BitView )
			__BitXorWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function xor_with( readonly other as std.MutableBitView )
			__BitXorWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function xor_with( readonly other as std.DynamicBitset )
			__BitXorWith( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function and_not_with( readonly other as std.BitView )
			__BitAndNotWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_not_with( readonly other as std.MutableBitView )
			__BitAndNotWith( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_not_with( readonly other as std.DynamicBitset )
			__BitAndNotWith( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		' Sequence & combinatorial mutations
		unsafe function copy_from( readonly src as std.BitView )
			Pre( __bit_count = src.size( ), "bit sizes do not match" )
			__BitCopyForward( __data, __bit_offset, src.__Data( ), src.__BitOffset( ), __bit_count )
		endfunction

		unsafe function copy_from( readonly src as std.MutableBitView )
			Pre( __bit_count = src.size( ), "bit sizes do not match" )
			__BitCopyForward( __data, __bit_offset, src.__Data( ), src.__BitOffset( ), __bit_count )
		endfunction

		unsafe function copy_from( readonly src as std.DynamicBitset )
			Pre( __bit_count = src.size( ), "bit sizes do not match" )
			__BitCopyForward( __data, __bit_offset, src.__Data( ), 0, __bit_count )
		endfunction

		unsafe function swap_ranges( readonly other as std.MutableBitView )
			__BitSwapRanges( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function swap_ranges( other as std.DynamicBitset mutable )
			__BitSwapRanges( __data, __bit_offset, __bit_count, other.__DataMut( ), 0, other.size( ) )
		endfunction

		unsafe function reverse( )
			__BitReverseRange( __data, __bit_offset, 0, __bit_count )
		endfunction

		unsafe function rotate_left( n as Int64 )
			__BitRotateLeft( __data, __bit_offset, __bit_count, n )
		endfunction

		unsafe function rotate_right( n as Int64 )
			__BitRotateRight( __data, __bit_offset, __bit_count, n )
		endfunction

		unsafe function shift_left( n as Int64 )
			__BitShiftLeft( __data, __bit_offset, __bit_count, n )
		endfunction

		unsafe function shift_right( n as Int64 )
			__BitShiftRight( __data, __bit_offset, __bit_count, n )
		endfunction

		unsafe function next_combination( ) as Boolean
			return __BitNextCombination( __data, __bit_offset, __bit_count )
		endfunction

		' Read queries
		unsafe function count( ) as Int64
			return __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_ones( ) as Int64
			return __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_zeros( ) as Int64
			return __bit_count - __BitCountOnes( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function any( ) as Boolean
			return __BitAny( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function none( ) as Boolean
			return not __BitAny( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function all( ) as Boolean
			return __BitAll( __data, __bit_offset, __bit_count )
		endfunction

		unsafe function count_leading_zeros( ) as Int64
			return __BitCountLeading( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function count_leading_ones( ) as Int64
			return __BitCountLeading( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function count_trailing_zeros( ) as Int64
			return __BitCountTrailing( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function count_trailing_ones( ) as Int64
			return __BitCountTrailing( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function find_first_one( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( __data, __bit_offset, __bit_count, true, start )
		endfunction

		unsafe function find_first_zero( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( __data, __bit_offset, __bit_count, false, start )
		endfunction

		unsafe function find_last_one( ) as Optional( of Int64 )
			return __BitFindLast( __data, __bit_offset, __bit_count, true )
		endfunction

		unsafe function find_last_zero( ) as Optional( of Int64 )
			return __BitFindLast( __data, __bit_offset, __bit_count, false )
		endfunction

		unsafe function find_run_of_ones( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( __data, __bit_offset, __bit_count, length, true, start )
		endfunction

		unsafe function find_run_of_zeros( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( __data, __bit_offset, __bit_count, length, false, start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.BitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.MutableBitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.DynamicBitset, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( __data, __bit_offset, __bit_count, pattern.__Data( ), 0, pattern.size( ), start )
		endfunction

		unsafe function each_one( of F )( work as F ) where __EachBitCallback( F )
			var words = ( __bit_count + 63 ) >> 6
			for i = 0 to words
				var w = __BitReadWord( __data, __bit_offset, __bit_count, i )
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		unsafe function each_zero( of F )( work as F ) where __EachBitCallback( F )
			var words = ( __bit_count + 63 ) >> 6
			for i = 0 to words
				var remaining = std.math.min( 64, __bit_count - i * 64 )
				var w = ( !__BitReadWord( __data, __bit_offset, __bit_count, i ) ) & __BitMask64( remaining )
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		unsafe function rank_ones( pos as Int64 ) as Int64
			return __BitRank( __data, __bit_offset, __bit_count, pos, true )
		endfunction

		unsafe function rank_zeros( pos as Int64 ) as Int64
			return __BitRank( __data, __bit_offset, __bit_count, pos, false )
		endfunction

		unsafe function select_one( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( __data, __bit_offset, __bit_count, k, true )
		endfunction

		unsafe function select_zero( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( __data, __bit_offset, __bit_count, k, false )
		endfunction

		unsafe function is_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsProperSubsetOf( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_superset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function is_superset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function is_superset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), 0, other.size( ), __data, __bit_offset, __bit_count )
		endfunction

		unsafe function intersects( readonly other as std.BitView ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.MutableBitView ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.DynamicBitset ) as Boolean
			return __BitIntersects( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		function is_disjoint( readonly other as std.BitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.MutableBitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.DynamicBitset ) as Boolean
			return not intersects( other )
		endfunction

		unsafe function hamming_distance( readonly other as std.BitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.BitView ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.MutableBitView ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAnd( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.BitView ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.MutableBitView ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.DynamicBitset ) as Int64
			return __BitCountOr( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.BitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.BitView ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.MutableBitView ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAndNot( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.BitView ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.MutableBitView ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.DynamicBitset ) as Optional( of Int64 )
			return __BitMismatch( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.BitView ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.MutableBitView ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.DynamicBitset ) as Int32
			return __BitCompare( __data, __bit_offset, __bit_count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function hash( ) as UInt64
			return __BitHash( __data, __bit_offset, __bit_count )
		endfunction

		unsafe operator as String
			return __BitToString( __data, __bit_offset, __bit_count )
		endoperator
	endclass

	' ------------------------------------------------------------------------
	' std.DynamicBitset: owning dynamic-size bit container
	' ------------------------------------------------------------------------
	class DynamicBitset
		private var __words as UInt64[]
		private var __count = 0 as Int64

		function DynamicBitset( )
		endfunction

		function DynamicBitset( count as Int64, initial as Boolean = false )
			Pre( count >= 0, "DynamicBitset size is negative" )
			if count > 0 then
				var nw = ( count + 63 ) >> 6
				if initial then
					__words = UInt64[nw]( !( 0u ) )
				else
					__words = UInt64[nw]
				endif
				__count = count
				__mask_tail( )
			endif
		endfunction

		unsafe function DynamicBitset( readonly view as std.BitView )
			var n = view.size( )
			if n > 0 then
				var nw = ( n + 63 ) >> 6
				__words = UInt64[nw]
				__count = n
				__BitCopyForward( std.sys.handle_to( __words ), 0, view.__Data( ), view.__BitOffset( ), n )
			endif
		endfunction

		unsafe function DynamicBitset( readonly view as std.MutableBitView )
			var n = view.size( )
			if n > 0 then
				var nw = ( n + 63 ) >> 6
				__words = UInt64[nw]
				__count = n
				__BitCopyForward( std.sys.handle_to( __words ), 0, view.__Data( ), view.__BitOffset( ), n )
			endif
		endfunction

		function DynamicBitset( readonly bits as String )
			var units = bits.code_units( )
			var n = units.size( )
			if n > 0 then
				var nw = ( n + 63 ) >> 6
				__words = UInt64[nw]
				__count = n
				for i = 0 to n
					var u = units[i] as UInt8
					if u = ( 49 as UInt8 ) then
						var wi = i >> 6
						__words[wi] = __words[wi] | ( 1u << ( i & 63 ) )
					elseif u <> ( 48 as UInt8 ) then
						precondition_violation( "DynamicBitset binary string must contain only '0' and '1'" )
					endif
				next
			endif
		endfunction

		unsafe function __Data( ) as Handle
			return std.sys.handle_of( __words )
		endfunction

		unsafe function __DataMut( ) as Handle
			return std.sys.handle_to( __words )
		endfunction

		private function __mask_tail( )
			var remaining = __count & 63
			if remaining <> 0 then
				var last = __words.size( ) - 1
				__words[last] = __words[last] & __BitMask64( remaining )
			endif
		endfunction

		function size( ) as Int64
			return __count
		endfunction

		function is_empty( ) as Boolean
			return __count = 0
		endfunction

		function capacity( ) as Int64
			return __words.size( ) * 64
		endfunction

		function reserve( bit_count as Int64 )
			Pre( bit_count >= 0, "DynamicBitset reserve count is negative" )
			var nw = ( bit_count + 63 ) >> 6
			__words.reserve( nw )
		endfunction

		function clear( )
			__words.clear( )
			__count = 0
		endfunction

		unsafe function resize( new_count as Int64, fill_val as Boolean = false )
			Pre( new_count >= 0, "DynamicBitset resize count is negative" )
			var old_count = __count
			if new_count = old_count then
				return
			endif
			var new_words = ( new_count + 63 ) >> 6
			if new_count < old_count then
				__words.resize( new_words )
				__count = new_count
				__mask_tail( )
			else
				__words.resize( new_words )
				__count = new_count
				if fill_val then
					__BitFillRange( std.sys.handle_to( __words ), 0, old_count, new_count - old_count, true )
				endif
			endif
		endfunction

		operator []( index as Int64 ) as Boolean
			Pre( index >= 0 and index < __count, "DynamicBitset index out of range" )
			return ( ( __words[index >> 6] >> ( index & 63 ) ) & 1u ) <> 0u
		endoperator

		operator []=( index as Int64, value as Boolean )
			Pre( index >= 0 and index < __count, "DynamicBitset index out of range" )
			var wi = index >> 6
			var mask = 1u << ( index & 63 )
			if value then
				__words[wi] = __words[wi] | mask
			else
				__words[wi] = __words[wi] & !mask
			endif
		endoperator

		function front( ) as Boolean
			Pre( __count > 0, "DynamicBitset is empty" )
			return self[0]
		endfunction

		function back( ) as Boolean
			Pre( __count > 0, "DynamicBitset is empty" )
			return self[__count - 1]
		endfunction

		function append( bit as Boolean )
			var idx = __count
			if ( idx & 63 ) = 0 then
				__words.append( 0u )
			endif
			__count = idx + 1
			if bit then
				var wi = idx >> 6
				__words[wi] = __words[wi] | ( 1u << ( idx & 63 ) )
			endif
		endfunction

		function pop( ) as Boolean
			Pre( __count > 0, "DynamicBitset is empty" )
			var idx = __count - 1
			var val = self[idx]
			var wi = idx >> 6
			__words[wi] = __words[wi] & !( 1u << ( idx & 63 ) )
			__count = idx
			if ( idx & 63 ) = 0 then
				__words.pop( )
			endif
			return val
		endfunction

		unsafe function append_bits( readonly view as std.BitView )
			var n = view.size( )
			if n = 0 then
				return
			endif
			var old_count = __count
			resize( old_count + n, false )
			var abs_dst = old_count
			__BitCopyForward( std.sys.offset( std.sys.handle_to( __words ), abs_dst >> 3 ), abs_dst & 7, view.__Data( ), view.__BitOffset( ), n )
		endfunction

		unsafe function append_bits( readonly view as std.MutableBitView )
			var n = view.size( )
			if n = 0 then
				return
			endif
			var old_count = __count
			resize( old_count + n, false )
			var abs_dst = old_count
			__BitCopyForward( std.sys.offset( std.sys.handle_to( __words ), abs_dst >> 3 ), abs_dst & 7, view.__Data( ), view.__BitOffset( ), n )
		endfunction

		unsafe function append_bits( readonly other as std.DynamicBitset )
			var n = other.size( )
			if n = 0 then
				return
			endif
			var old_count = __count
			resize( old_count + n, false )
			var abs_dst = old_count
			__BitCopyForward( std.sys.offset( std.sys.handle_to( __words ), abs_dst >> 3 ), abs_dst & 7, other.__Data( ), 0, n )
		endfunction

		function append_field( count as Int64, value as UInt64 )
			Pre( count >= 1 and count <= 64, "field count out of range" )
			Pre( value <= __BitMask64( count ), "value does not fit in the bits" )
			var old_count = __count
			resize( old_count + count, false )
			set_field( old_count, count, value )
		endfunction

		unsafe function insert( index as Int64, bit as Boolean )
			Pre( index >= 0 and index <= __count, "DynamicBitset insert index out of range" )
			var old_count = __count
			resize( old_count + 1, false )
			if index < old_count then
				var d = std.sys.handle_to( __words )
				var src_abs = index
				var dst_abs = index + 1
				__BitCopyBackward( std.sys.offset( d, dst_abs >> 3 ), dst_abs & 7, std.sys.offset( d, src_abs >> 3 ), src_abs & 7, old_count - index )
			endif
			self[index] = bit
		endfunction

		unsafe function remove( index as Int64, count as Int64 = 1 )
			Pre( index >= 0 and count >= 0 and count <= __count - index, "DynamicBitset remove range out of range" )
			if count = 0 then
				return
			endif
			var tail = __count - ( index + count )
			if tail > 0 then
				var d = std.sys.handle_to( __words )
				var src_abs = index + count
				var dst_abs = index
				__BitCopyForward( std.sys.offset( d, dst_abs >> 3 ), dst_abs & 7, std.sys.offset( d, src_abs >> 3 ), src_abs & 7, tail )
			endif
			resize( __count - count, false )
		endfunction

		' Byte conversions
		unsafe function to_bytes_le( ) as Byte[]
			var nbytes = ( __count + 7 ) >> 3
			var result = Byte[nbytes]
			if nbytes > 0 then
				var src = std.sys.view( UInt8, std.sys.handle_of( __words ), nbytes )
				for i = 0 to nbytes
					result[i] = src[i] as Byte
				next
			endif
			return result
		endfunction

		unsafe function to_bytes_be( ) as Byte[]
			var nbytes = ( __count + 7 ) >> 3
			var result = Byte[nbytes]
			if nbytes > 0 then
				var src = std.sys.view( UInt8, std.sys.handle_of( __words ), nbytes )
				for i = 0 to nbytes
					result[nbytes - 1 - i] = src[i] as Byte
				next
			endif
			return result
		endfunction

		' Single-bit and bulk mutations
		function set( index as Int64 )
			self[index] = true
		endfunction

		function reset( index as Int64 )
			self[index] = false
		endfunction

		function flip( index as Int64 )
			self[index] = not self[index]
		endfunction

		function set_bits( ...positions as Int64 )
			foreach position in positions
				self[position] = true
			next
		endfunction

		function set( )
			for i = 0 to __words.size( )
				__words[i] = !( 0u )
			next
			__mask_tail( )
		endfunction

		function reset( )
			for i = 0 to __words.size( )
				__words[i] = 0u
			next
		endfunction

		function fill( value as Boolean )
			if value then
				set( )
			else
				reset( )
			endif
		endfunction

		function flip( )
			for i = 0 to __words.size( )
				__words[i] = !__words[i]
			next
			__mask_tail( )
		endfunction

		' Bitfields & endianness
		unsafe function get_field( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( std.sys.handle_of( __words ), 0, __count, first, count )
		endfunction

		unsafe function get_field_le( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldLE( std.sys.handle_of( __words ), 0, __count, first, count )
		endfunction

		unsafe function get_field_be( first as Int64, count as Int64 ) as UInt64
			return __BitGetFieldBE( std.sys.handle_of( __words ), 0, __count, first, count )
		endfunction

		unsafe function set_field( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldLE( std.sys.handle_to( __words ), 0, __count, first, count, value )
		endfunction

		unsafe function set_field_le( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldLE( std.sys.handle_to( __words ), 0, __count, first, count, value )
		endfunction

		unsafe function set_field_be( first as Int64, count as Int64, value as UInt64 )
			__BitSetFieldBE( std.sys.handle_to( __words ), 0, __count, first, count, value )
		endfunction

		unsafe function reverse_bytes( )
			__BitReverseBytes( std.sys.handle_to( __words ), 0, __count )
		endfunction

		unsafe function reverse_bits_in_bytes( )
			__BitReverseBitsInBytes( std.sys.handle_to( __words ), 0, __count )
		endfunction

		' In-place bitwise operations
		unsafe function and_with( readonly other as std.BitView )
			__BitAndWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_with( readonly other as std.MutableBitView )
			__BitAndWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		function and_with( readonly other as std.DynamicBitset )
			Pre( __count = other.__count, "bit sizes do not match" )
			for i = 0 to __words.size( )
				__words[i] = __words[i] & other.__words[i]
			next
		endfunction

		unsafe function or_with( readonly other as std.BitView )
			__BitOrWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function or_with( readonly other as std.MutableBitView )
			__BitOrWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		function or_with( readonly other as std.DynamicBitset )
			Pre( __count = other.__count, "bit sizes do not match" )
			for i = 0 to __words.size( )
				__words[i] = __words[i] | other.__words[i]
			next
		endfunction

		unsafe function xor_with( readonly other as std.BitView )
			__BitXorWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function xor_with( readonly other as std.MutableBitView )
			__BitXorWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		function xor_with( readonly other as std.DynamicBitset )
			Pre( __count = other.__count, "bit sizes do not match" )
			for i = 0 to __words.size( )
				__words[i] = __words[i] ^ other.__words[i]
			next
		endfunction

		unsafe function and_not_with( readonly other as std.BitView )
			__BitAndNotWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function and_not_with( readonly other as std.MutableBitView )
			__BitAndNotWith( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		function and_not_with( readonly other as std.DynamicBitset )
			Pre( __count = other.__count, "bit sizes do not match" )
			for i = 0 to __words.size( )
				__words[i] = __words[i] & !other.__words[i]
			next
		endfunction

		' Sequence & combinatorial mutations
		unsafe function copy_from( readonly src as std.BitView )
			Pre( __count = src.size( ), "bit sizes do not match" )
			__BitCopyForward( std.sys.handle_to( __words ), 0, src.__Data( ), src.__BitOffset( ), __count )
		endfunction

		unsafe function copy_from( readonly src as std.MutableBitView )
			Pre( __count = src.size( ), "bit sizes do not match" )
			__BitCopyForward( std.sys.handle_to( __words ), 0, src.__Data( ), src.__BitOffset( ), __count )
		endfunction

		function copy_from( readonly src as std.DynamicBitset )
			Pre( __count = src.__count, "bit sizes do not match" )
			for i = 0 to __words.size( )
				__words[i] = src.__words[i]
			next
		endfunction

		unsafe function swap_ranges( readonly other as std.MutableBitView )
			__BitSwapRanges( std.sys.handle_to( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		function swap_ranges( other as std.DynamicBitset mutable )
			Pre( __count = other.__count, "bit sizes do not match" )
			swap( __words, other.__words )
		endfunction

		unsafe function reverse( )
			__BitReverseRange( std.sys.handle_to( __words ), 0, 0, __count )
		endfunction

		unsafe function rotate_left( n as Int64 )
			__BitRotateLeft( std.sys.handle_to( __words ), 0, __count, n )
		endfunction

		unsafe function rotate_right( n as Int64 )
			__BitRotateRight( std.sys.handle_to( __words ), 0, __count, n )
		endfunction

		unsafe function shift_left( n as Int64 )
			__BitShiftLeft( std.sys.handle_to( __words ), 0, __count, n )
		endfunction

		unsafe function shift_right( n as Int64 )
			__BitShiftRight( std.sys.handle_to( __words ), 0, __count, n )
		endfunction

		unsafe function next_combination( ) as Boolean
			return __BitNextCombination( std.sys.handle_to( __words ), 0, __count )
		endfunction

		' Read queries
		function count( ) as Int64
			var total = 0
			foreach w in __words
				total = total + w.count_ones( )
			next
			return total
		endfunction

		function count_ones( ) as Int64
			return count( )
		endfunction

		function count_zeros( ) as Int64
			return __count - count( )
		endfunction

		function any( ) as Boolean
			foreach w in __words
				if w <> 0u then
					return true
				endif
			next
			return false
		endfunction

		function none( ) as Boolean
			return not any( )
		endfunction

		function all( ) as Boolean
			var nw = __words.size( )
			if nw = 0 then
				return true
			endif
			for i = 0 to nw - 1
				if __words[i] <> !( 0u ) then
					return false
				endif
			next
			var remaining = __count & 63
			if remaining = 0 then
				return __words[nw - 1] = !( 0u )
			endif
			return __words[nw - 1] = __BitMask64( remaining )
		endfunction

		unsafe function count_leading_zeros( ) as Int64
			return __BitCountLeading( std.sys.handle_of( __words ), 0, __count, false )
		endfunction

		unsafe function count_leading_ones( ) as Int64
			return __BitCountLeading( std.sys.handle_of( __words ), 0, __count, true )
		endfunction

		unsafe function count_trailing_zeros( ) as Int64
			return __BitCountTrailing( std.sys.handle_of( __words ), 0, __count, false )
		endfunction

		unsafe function count_trailing_ones( ) as Int64
			return __BitCountTrailing( std.sys.handle_of( __words ), 0, __count, true )
		endfunction

		unsafe function find_first_one( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( std.sys.handle_of( __words ), 0, __count, true, start )
		endfunction

		unsafe function find_first_zero( start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindFirst( std.sys.handle_of( __words ), 0, __count, false, start )
		endfunction

		unsafe function find_last_one( ) as Optional( of Int64 )
			return __BitFindLast( std.sys.handle_of( __words ), 0, __count, true )
		endfunction

		unsafe function find_last_zero( ) as Optional( of Int64 )
			return __BitFindLast( std.sys.handle_of( __words ), 0, __count, false )
		endfunction

		unsafe function find_run_of_ones( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( std.sys.handle_of( __words ), 0, __count, length, true, start )
		endfunction

		unsafe function find_run_of_zeros( length as Int64, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindRun( std.sys.handle_of( __words ), 0, __count, length, false, start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.BitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( std.sys.handle_of( __words ), 0, __count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.MutableBitView, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( std.sys.handle_of( __words ), 0, __count, pattern.__Data( ), pattern.__BitOffset( ), pattern.size( ), start )
		endfunction

		unsafe function find_pattern( readonly pattern as std.DynamicBitset, start as Int64 = 0 ) as Optional( of Int64 )
			return __BitFindPattern( std.sys.handle_of( __words ), 0, __count, pattern.__Data( ), 0, pattern.size( ), start )
		endfunction

		function each_one( of F )( work as F ) where __EachBitCallback( F )
			for i = 0 to __words.size( )
				var w = __words[i]
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		function each_zero( of F )( work as F ) where __EachBitCallback( F )
			for i = 0 to __words.size( )
				var remaining = std.math.min( 64, __count - i * 64 )
				var w = ( !__words[i] ) & __BitMask64( remaining )
				var base_idx = i * 64
				while w <> 0u
					work( base_idx + w.count_trailing_zeros( ) )
					w = w & ( w - 1u )
				wend
			next
		endfunction

		unsafe function rank_ones( pos as Int64 ) as Int64
			return __BitRank( std.sys.handle_of( __words ), 0, __count, pos, true )
		endfunction

		unsafe function rank_zeros( pos as Int64 ) as Int64
			return __BitRank( std.sys.handle_of( __words ), 0, __count, pos, false )
		endfunction

		unsafe function select_one( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( std.sys.handle_of( __words ), 0, __count, k, true )
		endfunction

		unsafe function select_zero( k as Int64 ) as Optional( of Int64 )
			return __BitSelect( std.sys.handle_of( __words ), 0, __count, k, false )
		endfunction

		unsafe function is_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.BitView ) as Boolean
			return __BitIsProperSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsProperSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function is_proper_subset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsProperSubsetOf( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function is_superset_of( readonly other as std.BitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), std.sys.handle_of( __words ), 0, __count )
		endfunction

		unsafe function is_superset_of( readonly other as std.MutableBitView ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), other.__BitOffset( ), other.size( ), std.sys.handle_of( __words ), 0, __count )
		endfunction

		unsafe function is_superset_of( readonly other as std.DynamicBitset ) as Boolean
			return __BitIsSubsetOf( other.__Data( ), 0, other.size( ), std.sys.handle_of( __words ), 0, __count )
		endfunction

		unsafe function intersects( readonly other as std.BitView ) as Boolean
			return __BitIntersects( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.MutableBitView ) as Boolean
			return __BitIntersects( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function intersects( readonly other as std.DynamicBitset ) as Boolean
			return __BitIntersects( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		function is_disjoint( readonly other as std.BitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.MutableBitView ) as Boolean
			return not intersects( other )
		endfunction

		function is_disjoint( readonly other as std.DynamicBitset ) as Boolean
			return not intersects( other )
		endfunction

		unsafe function hamming_distance( readonly other as std.BitView ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function hamming_distance( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.BitView ) as Int64
			return __BitCountAnd( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.MutableBitView ) as Int64
			return __BitCountAnd( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAnd( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.BitView ) as Int64
			return __BitCountOr( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.MutableBitView ) as Int64
			return __BitCountOr( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_or( readonly other as std.DynamicBitset ) as Int64
			return __BitCountOr( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.BitView ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.MutableBitView ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_xor( readonly other as std.DynamicBitset ) as Int64
			return __BitCountXor( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.BitView ) as Int64
			return __BitCountAndNot( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.MutableBitView ) as Int64
			return __BitCountAndNot( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function count_and_not( readonly other as std.DynamicBitset ) as Int64
			return __BitCountAndNot( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.BitView ) as Optional( of Int64 )
			return __BitMismatch( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.MutableBitView ) as Optional( of Int64 )
			return __BitMismatch( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function mismatch( readonly other as std.DynamicBitset ) as Optional( of Int64 )
			return __BitMismatch( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.BitView ) as Int32
			return __BitCompare( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.MutableBitView ) as Int32
			return __BitCompare( std.sys.handle_of( __words ), 0, __count, other.__Data( ), other.__BitOffset( ), other.size( ) )
		endfunction

		unsafe function compare( readonly other as std.DynamicBitset ) as Int32
			return __BitCompare( std.sys.handle_of( __words ), 0, __count, other.__Data( ), 0, other.size( ) )
		endfunction

		function hash( ) as UInt64
			var h = std.hash( __count )
			foreach w in __words
				h = std.hash( h, w )
			next
			return h
		endfunction

		unsafe operator as String
			return __BitToString( std.sys.handle_of( __words ), 0, __count )
		endoperator
	endclass

	function dynamic_bitset_from_bytes_le( readonly bytes as Byte[] ) as std.DynamicBitset
		var n = bytes.size( )
		var result = std.DynamicBitset( n * 8, false )
		for i = 0 to n
			result.set_field_le( i * 8, 8, ( bytes[i] as UInt8 ) as UInt64 )
		next
		return result
	endfunction

	function dynamic_bitset_from_bytes_be( readonly bytes as Byte[] ) as std.DynamicBitset
		var n = bytes.size( )
		var result = std.DynamicBitset( n * 8, false )
		for i = 0 to n
			result.set_field_le( i * 8, 8, ( bytes[n - 1 - i] as UInt8 ) as UInt64 )
		next
		return result
	endfunction
endnamespace

' ----------------------------------------------------------------------------
' Operators for std.Bitset( of T )
' ----------------------------------------------------------------------------

operator &( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 6 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) & rhs.bits( ) )
endoperator

operator ^( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 7 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) ^ rhs.bits( ) )
endoperator

operator |( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 8 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) | rhs.bits( ) )
endoperator

operator !( of T )( value as std.Bitset( of T ) ) precedence 2 as std.Bitset( of T )
	return std.Bitset( of T )( !value.bits( ) )
endoperator

operator =( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 10 as Boolean
	return lhs.bits( ) = rhs.bits( )
endoperator

operator <>( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 10 as Boolean
	return lhs.bits( ) <> rhs.bits( )
endoperator

' ----------------------------------------------------------------------------
' Operators for std.DynamicBitset
' ----------------------------------------------------------------------------

operator &( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 6 as std.DynamicBitset
	var result = lhs
	result.and_with( rhs )
	return result
endoperator

operator ^( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 7 as std.DynamicBitset
	var result = lhs
	result.xor_with( rhs )
	return result
endoperator

operator |( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 8 as std.DynamicBitset
	var result = lhs
	result.or_with( rhs )
	return result
endoperator

operator !( readonly value as std.DynamicBitset ) precedence 2 as std.DynamicBitset
	var result = value
	result.flip( )
	return result
endoperator

operator <<( readonly lhs as std.DynamicBitset, n as Int64 ) precedence 5 as std.DynamicBitset
	var result = lhs
	result.shift_left( n )
	return result
endoperator

operator >>( readonly lhs as std.DynamicBitset, n as Int64 ) precedence 5 as std.DynamicBitset
	var result = lhs
	result.shift_right( n )
	return result
endoperator

operator <=>( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

unsafe operator =( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return __BitEqual( lhs.__Data( ), 0, lhs.size( ), rhs.__Data( ), 0, rhs.size( ) )
endoperator

unsafe operator <>( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return not __BitEqual( lhs.__Data( ), 0, lhs.size( ), rhs.__Data( ), 0, rhs.size( ) )
endoperator

operator <( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return lhs.compare( rhs ) < ( 0 as Int32 )
endoperator

operator <=( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return lhs.compare( rhs ) <= ( 0 as Int32 )
endoperator

operator >( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return lhs.compare( rhs ) > ( 0 as Int32 )
endoperator

operator >=( readonly lhs as std.DynamicBitset, readonly rhs as std.DynamicBitset ) precedence 10 as Boolean
	return lhs.compare( rhs ) >= ( 0 as Int32 )
endoperator

' ----------------------------------------------------------------------------
' Comparison operators for std.BitView and std.MutableBitView
' ----------------------------------------------------------------------------

operator <=>( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

unsafe operator =( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

unsafe operator <>( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return not __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

operator <( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) < ( 0 as Int32 )
endoperator

operator <=( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) <= ( 0 as Int32 )
endoperator

operator >( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) > ( 0 as Int32 )
endoperator

operator >=( readonly lhs as std.BitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) >= ( 0 as Int32 )
endoperator

operator <=>( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

unsafe operator =( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

unsafe operator <>( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return not __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

operator <( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) < ( 0 as Int32 )
endoperator

operator <=( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) <= ( 0 as Int32 )
endoperator

operator >( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) > ( 0 as Int32 )
endoperator

operator >=( readonly lhs as std.MutableBitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return lhs.compare( rhs ) >= ( 0 as Int32 )
endoperator

operator <=>( readonly lhs as std.BitView, readonly rhs as std.MutableBitView ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

unsafe operator =( readonly lhs as std.BitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

unsafe operator <>( readonly lhs as std.BitView, readonly rhs as std.MutableBitView ) precedence 10 as Boolean
	return not __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

operator <=>( readonly lhs as std.MutableBitView, readonly rhs as std.BitView ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

unsafe operator =( readonly lhs as std.MutableBitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator

unsafe operator <>( readonly lhs as std.MutableBitView, readonly rhs as std.BitView ) precedence 10 as Boolean
	return not __BitEqual( lhs.__Data( ), lhs.__BitOffset( ), lhs.size( ), rhs.__Data( ), rhs.__BitOffset( ), rhs.size( ) )
endoperator
