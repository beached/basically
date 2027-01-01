' ----------------------------------------------------------------------------
' Bits
' ----------------------------------------------------------------------------

declare function __ByteSwap intrinsic "llvm.bswap" ( value as UInt64 ) as UInt64
declare function __TrailingZeros intrinsic "llvm.cttz" ( value as UInt64, zero_is_poison as Boolean ) as UInt64
declare function __PopCount intrinsic "llvm.ctpop" ( value as UInt64 ) as UInt64
declare function __Pclmulqdq intrinsic "llvm.x86.pclmulqdq" ( a as std.simd.Int64x2, b as std.simd.Int64x2, imm as Int8 ) as std.simd.Int64x2
declare function __Pext64 intrinsic "llvm.x86.bmi.pext.64" ( values as UInt64, selection as UInt64 ) as UInt64
declare function __CompressB512 intrinsic "llvm.x86.avx512.mask.compress" ( values as std.simd.UInt8x64, passthru as std.simd.UInt8x64, mask as std.simd.Booleanx64 ) as std.simd.UInt8x64

' The methods of arrays that are written here: a.find( x ) is a call of
' __array_find( a, x ), and so on.  values is untyped so that it can be a fixed
' array too
function __has_equals( T as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( T ) = std.refl.value( T ) )
endfunction

function __has_less( T as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction

' Whether test is a function that takes a T and gives a Boolean
function __tests( F as Type const, T as Type const ) as Boolean
	return std.refl.is_valid( not std.refl.value( F )( std.refl.value( T ) ) )
endfunction

' Whether before is a function that takes two Ts and gives a Boolean
function __orders( F as Type const, T as Type const ) as Boolean
	return std.refl.is_valid( not std.refl.value( F )( std.refl.value( T ), std.refl.value( T ) ) )
endfunction

' Whether a T is only its bytes, so that copying one is fast
function __is_plain( T as Type const ) as Boolean
	return not std.refl.is_class( T ) and not std.refl.is_union( T ) and not std.refl.is_valid( std.refl.rank( T ) )
endfunction

function __is_float( T as Type const ) as Boolean
	return T is Float32 or T is Float64
endfunction

' Whether a < alone does not order two Ts: a floating point number can be NaN,
' and the < of vectors compares each lane
function __is_lanewise_ordered( T as Type const ) as Boolean
	return __is_float( T ) or std.refl.is_valid( std.simd.lanes( std.refl.value( T ) ) )
endfunction

function __is_integer( T as Type const ) as Boolean
	return __is_plain( T ) and std.refl.is_valid( std.refl.value( T ) & std.refl.value( T ) )
endfunction

' Whether an array of Ts can be searched: its elements have an =, or are Bytes,
' which are compared as the numbers they hold
function __can_find( T as Type const ) as Boolean
	return __has_equals( T ) or T is Byte
endfunction

' Whether a T is one byte that can be searched for 16 at a time
function __is_unit( T as Type const ) as Boolean
	return T is Byte or T is Char8 or T is UInt8
endfunction

function __Found( index as Int64 ) as Optional( of Int64 )
	if index < 0 then
		return Optional( of Int64 )( )
	endif
	return std.some( index )
endfunction

unsafe function __array_find( readonly values, readonly value, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.typeof( value ) )
	pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsUnit( value as UInt8 ), start ) )
	else
		for i = start to const values.size( )
			if values[i] = value then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endif
endfunction

unsafe function __array_find_text( readonly values, readonly text as String, start as Int64 = 0 ) as Optional( of Int64 )
	pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	return __Found( __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), start ) )
endfunction

unsafe function __array_contains_text( readonly values, readonly text as String ) as Boolean
	return __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), 0 ) >= 0
endfunction

unsafe function __array_find_any( readonly values, readonly wanted, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsAnyUnit( std.sys.handle_of( wanted ), wanted.size( ) ), start ) )
	else
		for i = start to const values.size( )
			foreach w in wanted
				if values[i] = w then
					return std.some( i )
				endif
			next
		next
		return Optional( of Int64 )( )
	endif
endfunction

unsafe function __array_find_any_text( readonly values, readonly wanted as String, start as Int64 = 0 ) as Optional( of Int64 )
	pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	var from = wanted.__FirstUnit( )
	var count = wanted.__UnitCount( )
	' Part of another character would be found otherwise
	for i = 0 to count
		if __UnitAt( from, i ) >= ( 128 as UInt8 ) then
			precondition_violation( "wanted has characters that are not ASCII" )
		endif
	next
	return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsAnyUnit( from, count ), start ) )
endfunction

unsafe function __array_matches_at( readonly values, index as Int64, readonly other ) as Boolean where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
	if other.size( ) > values.size( ) - index then
		return false
	endif
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __SameUnits( std.sys.offset( std.sys.handle_of( values ), index ), std.sys.handle_of( other ), other.size( ) )
	else
		for i = 0 to const other.size( )
			if not ( values[index + i] = other[i] ) then
				return false
			endif
		next
		return true
	endif
endfunction

unsafe function __array_matches_at_text( readonly values, index as Int64, readonly text as String ) as Boolean
	pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
	var count = text.__UnitCount( )
	return count <= values.size( ) - index and __SameUnits( std.sys.offset( std.sys.handle_of( values ), index ), text.__FirstUnit( ), count )
endfunction

function __array_find_if( of F )( readonly values, test as F, start as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	for i = start to const values.size( )
		if test( values[i] ) then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __array_contains( readonly values, readonly value ) as Boolean where __can_find( std.refl.typeof( value ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __FindUnit( std.sys.handle_of( values ), values.size( ), __IsUnit( value as UInt8 ), 0 ) >= 0
	else
		foreach element in values
			if element = value then
				return true
			endif
		next
		return false
	endif
endfunction

function __array_contains_if( of F )( readonly values, test as F ) as Boolean where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	foreach element in values
		if test( element ) then
			return true
		endif
	next
	return false
endfunction

' The order of sort( ): <, with every NaN after the numbers
function __sorts_before( of T )( readonly a as T, readonly b as T ) as Boolean
	if __is_float( T ) then
		' As a < b or ( b <> b and a = a ), but as one test and one that nearly
		' always gives the same, which the CPU guesses
		return a = a and not ( a >= b )
	else
		return a < b
	endif
endfunction

' The items in order, those that are equal in the order they were.  Whatever
' before gives, the result has each item once.  are_values is whether before
' compares the items themselves, and not what they are the indices of
function __merge_sorted( of T, F )( readonly items as T[], before as F, are_values as Boolean const ) as T[]
	var from = items
	var into = items
	var size = from.size( )
	' Short runs are sorted by insertion, and then merged
	var width = 12
	for start = 0 to size step width
		for i = start + 1 to std.math.min( start + width, size )
			var item = from[i]
			var at = i
			while at > start and before( item, from[at - 1] )
				from[at] = from[at - 1]
				at = at - 1
			wend
			from[at] = item
		next
	next
	while width < size
		for start = 0 to size step width * 2
			var middle = std.math.min( start + width, size )
			var last = std.math.min( middle + width, size )
			var left = start
			var right = middle
			var at = start
			if are_values then
				while left < middle and right < last
					' Which comes first is as good as random, and a wrong guess by the
					' CPU costs more than the rest.  Written this way there is no branch
					var item = from[left]
					var other = from[right]
					var from_right = 0
					if before( other, item ) then
						item = other
						from_right = 1
					endif
					into[at] = item
					right = right + from_right
					left = left + 1 - from_right
					at = at + 1
				wend
			else
				' With a branch, the CPU guesses and starts to read what is compared
				' next, which takes longer than a wrong guess
				while left < middle and right < last
					if before( from[right], from[left] ) then
						into[at] = from[right]
						right = right + 1
					else
						into[at] = from[left]
						left = left + 1
					endif
					at = at + 1
				wend
			endif
			while left < middle
				into[at] = from[left]
				left = left + 1
				at = at + 1
			wend
			while right < last
				into[at] = from[right]
				right = right + 1
				at = at + 1
			wend
		next
		std.swap( from, into )
		width = width * 2
	wend
	return from
endfunction

' values only change once before has been called for the last time, so they are
' as they were when it throws
function __array_sort_by( of F )( values mutable, before as F ) where __orders( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	alias Item = std.refl.elementtype( std.refl.typeof( values ) )
	var size = values.size( )
	if __is_plain( Item ) then
		var items = Item[size]
		for i = 0 to size
			items[i] = values[i]
		next
		items = __merge_sorted( items, before, true )
		for i = 0 to size
			values[i] = items[i]
		next
	else
		' Where each element comes from is sorted, as they may not be copyable
		var order = Int64[size]
		for i = 0 to size
			order[i] = i
		next
		order = __merge_sorted( order, function( a as Int64, b as Int64 ) before( values[a], values[b] ), false )
		for start = 0 to size
			' Follows the elements that take each other's places
			var at = start
			while order[at] <> start
				var from = order[at]
				std.swap( values[at], values[from] )
				order[at] = at
				at = from
			wend
			order[at] = at
		next
	endif
endfunction

function __array_sort( values mutable ) where __has_less( std.refl.elementtype( std.refl.typeof( values ) ) )
	if __is_integer( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		' Equal integers cannot be told apart
		__array_unstable_sort( values )
	else
		__array_sort_by( values, function( a, b ) __sorts_before( a, b ) )
	endif
endfunction

function __array_unstable_sort( values mutable ) where __has_less( std.refl.elementtype( std.refl.typeof( values ) ) )
	__array_unstable_sort_by( values, function( a, b ) __sorts_before( a, b ) )
endfunction

' Elements only change places, so all are there when before throws
function __array_unstable_sort_by( of F )( values mutable, readonly before as F ) where __orders( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	var limit = 0
	var size = values.size( )
	while size > 0
		size = size / 2
		limit = limit + 2
	wend
	__quick_sort( values, 0, values.size( ), limit, before )
endfunction

' Sorts values[first] to values[last - 1].  After limit bad choices of the
' middle value, it changes to a heap sort, which is never slow
function __quick_sort( of F )( values mutable, first as Int64, last as Int64, limit as Int64, before as F )
	var begin = first
	var finish = last
	var remaining = limit
	while finish - begin > 16
		if remaining = 0 then
			__heap_sort( values, begin, finish, before )
			return
		endif
		remaining = remaining - 1
		' The middle one of three goes first
		var low = begin + 1
		var middle = begin + ( finish - begin ) / 2
		var high = finish - 1
		if before( values[middle], values[low] ) then
			std.swap( low, middle )
		endif
		if before( values[high], values[middle] ) then
			middle = high
			if before( values[middle], values[low] ) then
				middle = low
			endif
		endif
		std.swap( values[begin], values[middle] )
		var i = begin + 1
		var j = finish - 1
		loop
			while i <= j and before( values[i], values[begin] )
				i = i + 1
			wend
			while i <= j and before( values[begin], values[j] )
				j = j - 1
			wend
			if i >= j then
				break
			endif
			std.swap( values[i], values[j] )
			i = i + 1
			j = j - 1
		endloop
		if j > begin then
			std.swap( values[begin], values[j] )
		endif
		' The smaller part first, so that few calls are active at once
		if j - begin < finish - j then
			__quick_sort( values, begin, j, remaining, before )
			begin = j + 1
		else
			__quick_sort( values, j + 1, finish, remaining, before )
			finish = j
		endif
	wend
	for i = begin + 1 to finish
		var at = i
		while at > begin and before( values[at], values[at - 1] )
			std.swap( values[at], values[at - 1] )
			at = at - 1
		wend
	next
endfunction

function __heap_sort( of F )( values mutable, first as Int64, last as Int64, readonly before as F )
	var size = last - first
	for root = size / 2 - 1 to -1 step -1
		__sift_down( values, first, root, size, before )
	next
	for count = size - 1 to 0 step -1
		std.swap( values[first], values[first + count] )
		__sift_down( values, first, 0, count, before )
	next
endfunction

function __sift_down( of F )( values mutable, first as Int64, start as Int64, size as Int64, before as F )
	var root = start
	while root * 2 + 1 < size
		var child = root * 2 + 1
		if child + 1 < size and before( values[first + child], values[first + child + 1] ) then
			child = child + 1
		endif
		if not before( values[first + root], values[first + child] ) then
			return
		endif
		std.swap( values[first + root], values[first + child] )
		root = child
	wend
endfunction

namespace std
	' An Optional that has the value
	function some( of T )( readonly value as T ) as Optional( of T )
		post( Result.has_value( ) )
		return Optional( of T )( value )
	endfunction

	' The same, on the heap
	function box( of T )( readonly value as T ) as std.Box( of T )
		return std.Box( of T )( value )
	endfunction
endnamespace

namespace std.simd
	' Maximum entries written by flatten_bits / flatten_bits_dense
	const flatten_bits_capacity = 64

	' Native byte-vector width for the target CPU (64 on AVX-512BW, 32 on AVX2, 16 otherwise)
	function native_byte_lanes( ) as Int64
		when std.target.has( "avx512bw" ) then
			return 64
		elsewhen std.target.has( "avx2" ) then
			return 32
		else
			return 16
		endwhen
	endfunction

	' Bit n of the result is the xor of bits 0 through n.  Uses carry-less
	' multiply (PCLMULQDQ) on x86-64 when available, otherwise a shift ladder
	unsafe function prefix_xor( bits as UInt64 ) as UInt64
		when std.target.arch = "x86_64" and std.target.has( "pclmul" ) then
			var a = std.simd.Int64x2( bits.as_signed( ), 0 )
			var all_ones = std.simd.Int64x2( -1, -1 )
			return __Pclmulqdq( a, all_ones, 0 as Int8 )[0].as_unsigned( )
		else
			var b = bits
			b = b ^ ( b << 1u )
			b = b ^ ( b << 2u )
			b = b ^ ( b << 4u )
			b = b ^ ( b << 8u )
			b = b ^ ( b << 16u )
			b = b ^ ( b << 32u )
			return b
		endwhen
	endfunction

	' Packs the bits of values selected by selection into the low bits of the
	' result in ascending bit order (BMI2 PEXT on x86-64 when available)
	unsafe function compress_bits( values as UInt64, selection as UInt64 ) as UInt64
		when std.target.arch = "x86_64" and std.target.has( "bmi2" ) then
			return __Pext64( values, selection )
		else
			var result = 0u
			var out_bit = 1u
			var sel = selection
			while sel <> 0u
				var lowest = sel & ( ( !sel ).add_wrapped( 1u ) )
				if ( values & lowest ) <> 0u then
					result = result | out_bit
				endif
				sel = sel & sel.sub_wrapped( 1u )
				out_bit = out_bit << 1u
			wend
			return result
		endwhen
	endfunction

	function compress_bits( readonly values, selection as UInt64 ) as UInt64 where std.refl.is_valid( std.simd.bits( values ) )
		return std.simd.compress_bits( std.simd.bits( values ), selection )
	endfunction

	function compress_bits( readonly values, readonly selection ) as UInt64 where std.refl.is_valid( std.simd.bits( values ) ) and std.refl.is_valid( std.simd.bits( selection ) )
		return std.simd.compress_bits( std.simd.bits( values ), std.simd.bits( selection ) )
	endfunction

	' Writes base + n for each set bit n of bits (lowest bit first) into
	' output[start..], returning the number of set bits.  output must have at
	' least 64 entries from start on (entries past count have unspecified values)
	unsafe function flatten_bits( bits as UInt64, base as UInt32, output as MutableView( of UInt32[] ), start as Int64 = 0 ) as Int64
		pre( start >= 0 and output.size( ) - start >= 64, "flatten_bits needs room for 64 entries from start {}", start )
		var count = bits.count_ones( )
		when std.target.arch = "x86_64" and std.target.has( "avx512vbmi2" ) then
			var lanes = std.simd.UInt8x64( 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63 )
			var packed = __CompressB512( lanes, std.simd.UInt8x64( 0 ), std.simd.from_bits( std.simd.Booleanx64, bits ) )
			var off = std.simd.UInt32x16( base )
			var q0 = std.simd.shuffle( packed, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 ) as std.simd.UInt32x16
			std.simd.store( q0.add_wrapped( off ), output, start )
			if count > 16 then
				var q1 = std.simd.shuffle( packed, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 ) as std.simd.UInt32x16
				std.simd.store( q1.add_wrapped( off ), output, start + 16 )
				var q2 = std.simd.shuffle( packed, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47 ) as std.simd.UInt32x16
				std.simd.store( q2.add_wrapped( off ), output, start + 32 )
				var q3 = std.simd.shuffle( packed, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63 ) as std.simd.UInt32x16
				std.simd.store( q3.add_wrapped( off ), output, start + 48 )
			endif
			return count
		elsewhen std.target.arch = "aarch64" then
			var rev = bits.reverse_bits( )
			var entry = 0
			while entry < count
				var k = 0
				while k < 4
					var lane = rev.count_leading_zeros( )
					output[start + entry + k] = base.add_wrapped( lane as UInt32 )
					rev = rev & !( ( 1u << 63u ).shr_wrapped( lane ) )
					k = k + 1
				wend
				entry = entry + 4
			wend
			return count
		else
			var b = bits
			var entry = 0
			when std.target.has( "avx2" ) then
				const group = 4
			else
				const group = 8
			endwhen
			while entry < count
				var k = 0
				while k < group
					var lane = b.count_trailing_zeros( )
					output[start + entry + k] = base.add_wrapped( lane as UInt32 )
					b = b & b.sub_wrapped( 1u )
					k = k + 1
				wend
				entry = entry + group
			wend
			return count
		endwhen
	endfunction

	function flatten_bits( bits as UInt64, base as UInt32, output as UInt32[] mutable, start as Int64 = 0 ) as Int64
		return std.simd.flatten_bits( bits, base, output.mutable_view( ), start )
	endfunction

	' Variant of flatten_bits for blocks with many events: writes the first 12
	' entries unconditionally on AArch64 before looping in groups of 4
	unsafe function flatten_bits_dense( bits as UInt64, base as UInt32, output as MutableView( of UInt32[] ), start as Int64 = 0 ) as Int64
		pre( start >= 0 and output.size( ) - start >= 64, "flatten_bits_dense needs room for 64 entries from start {}", start )
		when std.target.arch = "aarch64" then
			var count = bits.count_ones( )
			var rev = bits.reverse_bits( )
			var entry = 0
			while entry < 12
				var lane = rev.count_leading_zeros( )
				output[start + entry] = base.add_wrapped( lane as UInt32 )
				rev = rev & !( ( 1u << 63u ).shr_wrapped( lane ) )
				entry = entry + 1
			wend
			while entry < count
				var k = 0
				while k < 4
					var lane = rev.count_leading_zeros( )
					output[start + entry + k] = base.add_wrapped( lane as UInt32 )
					rev = rev & !( ( 1u << 63u ).shr_wrapped( lane ) )
					k = k + 1
				wend
				entry = entry + 4
			wend
			return count
		else
			return std.simd.flatten_bits( bits, base, output, start )
		endwhen
	endfunction

	function flatten_bits_dense( bits as UInt64, base as UInt32, output as UInt32[] mutable, start as Int64 = 0 ) as Int64
		return std.simd.flatten_bits_dense( bits, base, output.mutable_view( ), start )
	endfunction

	' Writes each set bit position n (0..63) of bits into output[start..] as UInt8,
	' returning the number of set bits
	function flatten_mask( bits as UInt64, output as MutableView( of UInt8[] ), start as Int64 = 0 ) as Int64
		pre( start >= 0 and output.size( ) - start >= bits.count_ones( ), "flatten_mask needs room for {} entries from start {}", bits.count_ones( ), start )
		var b = bits
		var count = 0
		while b <> 0u
			output[start + count] = b.count_trailing_zeros( ) as UInt8
			b = b & b.sub_wrapped( 1u )
			count = count + 1
		wend
		return count
	endfunction

	function flatten_mask( bits as UInt64, output as UInt8[] mutable, start as Int64 = 0 ) as Int64
		return std.simd.flatten_mask( bits, output.mutable_view( ), start )
	endfunction
endnamespace
