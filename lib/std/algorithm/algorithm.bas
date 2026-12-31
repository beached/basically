' import std.algorithm: generic range algorithms for arrays, fixed arrays,
' View, MutableView, and user containers with size( ) and operator [].

function __AlgoIsMutableViewMatch( of T )( _ as MutableView( of T ) ) as Boolean
	return true
endfunction

function __AlgoIsMutableView( R as Type const ) as Boolean
	return std.refl.is_valid( __AlgoIsMutableViewMatch( std.refl.value( R ) ) )
endfunction

function __AlgoIsReadable( R as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( R ).size( ) + 0 ) and std.refl.is_valid( std.refl.value( R )[0] )
endfunction

function __AlgoIsWritableContainer( R as Type const ) as Boolean
	return not __AlgoIsMutableView( R ) and __AlgoIsReadable( R )
endfunction

function __AlgoHasEraseIf( C as Type const, F as Type const ) as Boolean
	return std.refl.is_class( C ) and std.refl.is_valid( std.refl.value( C ).erase_if( std.refl.value( F ) ) )
endfunction

function __AlgoIsErasableSequence( C as Type const ) as Boolean
	return __AlgoIsWritableContainer( C ) and std.refl.is_valid( std.refl.value( C ).remove( 0 as Int64, 0 as Int64 ) )
endfunction

function __AlgoGenerates( F as Type const, E as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( F )( ) )
endfunction

function __AlgoTransforms( F as Type const, A as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( F )( std.refl.value( A ) ) )
endfunction

function __AlgoCombines( F as Type const, A as Type const, B as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( F )( std.refl.value( A ), std.refl.value( B ) ) )
endfunction

function __AlgoCanEq( A as Type const, B as Type const ) as Boolean
	return std.refl.is_valid( std.refl.value( A ) = std.refl.value( B ) ) or ( A is Byte and B is Byte )
endfunction

function __AlgoEq( readonly a, readonly b ) as Boolean
	if std.refl.typeof( a ) is Byte and std.refl.typeof( b ) is Byte then
		return ( a as UInt8 ) = ( b as UInt8 )
	else
		return a = b
	endif
endfunction

function __AlgoSimdFind( Vec as Type const, readonly r, readonly needle, start as Int64 ) as Optional( of Int64 )
	var n = r.size( )
	var i = start
	var vneedle = Vec( needle )
	readonly var w = std.simd.lanes( vneedle )
	while i <= n - w
		var mask = std.simd.bits( Vec( r, i ) = vneedle ) as UInt64
		if mask <> 0u then
			return std.some( i + mask.count_trailing_zeros( ) )
		endif
		i = i + w
	wend
	while i < n
		if r[i] = needle then
			return std.some( i )
		endif
		i = i + 1
	wend
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdFindBytes( Vec as Type const, readonly r, needle as UInt8, start as Int64 ) as Optional( of Int64 )
	var n = r.size( )
	var i = start
	var vneedle = Vec( needle )
	readonly var w = std.simd.lanes( vneedle )
	while i <= n - w
		var mask = std.simd.bits( Vec( r, i ) = vneedle ) as UInt64
		if mask <> 0u then
			return std.some( i + mask.count_trailing_zeros( ) )
		endif
		i = i + w
	wend
	while i < n
		if ( r[i] as UInt8 ) = needle then
			return std.some( i )
		endif
		i = i + 1
	wend
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdFindLast( Vec as Type const, readonly r, readonly needle, limit as Int64 ) as Optional( of Int64 )
	var vneedle = Vec( needle )
	readonly var w = std.simd.lanes( vneedle )
	var i = limit - w
	while i >= 0
		var mask = std.simd.bits( Vec( r, i ) = vneedle ) as UInt64
		if mask <> 0u then
			return std.some( i + 63 - mask.count_leading_zeros( ) )
		endif
		i = i - w
	wend
	var rem_end = i + w - 1
	for j = rem_end to -1 step -1
		if r[j] = needle then
			return std.some( j )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdFindLastBytes( Vec as Type const, readonly r, needle as UInt8, limit as Int64 ) as Optional( of Int64 )
	var vneedle = Vec( needle )
	readonly var w = std.simd.lanes( vneedle )
	var i = limit - w
	while i >= 0
		var mask = std.simd.bits( Vec( r, i ) = vneedle ) as UInt64
		if mask <> 0u then
			return std.some( i + 63 - mask.count_leading_zeros( ) )
		endif
		i = i - w
	wend
	var rem_end = i + w - 1
	for j = rem_end to -1 step -1
		if ( r[j] as UInt8 ) = needle then
			return std.some( j )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function __AlgoFindLastIn( readonly r, readonly value, limit as Int64 ) as Optional( of Int64 )
	alias R = std.refl.typeof( r )
	alias E = std.refl.typeof( r[0] )
	if std.refl.typeof( value ) is E then
		if ( E is UInt8 or E is Byte or E is Char8 ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLastBytes( std.simd.UInt8x32, r, value as UInt8, limit )
			endif
			return __AlgoSimdFindLastBytes( std.simd.UInt8x16, r, value as UInt8, limit )
		elseif E is Int8 and std.refl.is_valid( std.simd.Int8x16( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Int8x32, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Int8x16, r, value, limit )
		elseif E is Int16 and std.refl.is_valid( std.simd.Int16x8( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Int16x16, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Int16x8, r, value, limit )
		elseif E is UInt16 and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.UInt16x16, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.UInt16x8, r, value, limit )
		elseif E is Int32 and std.refl.is_valid( std.simd.Int32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Int32x8, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Int32x4, r, value, limit )
		elseif E is UInt32 and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.UInt32x8, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.UInt32x4, r, value, limit )
		elseif E is Int64 and std.refl.is_valid( std.simd.Int64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Int64x4, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Int64x2, r, value, limit )
		elseif E is UInt64 and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.UInt64x4, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.UInt64x2, r, value, limit )
		elseif E is Float32 and std.refl.is_valid( std.simd.Float32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Float32x8, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Float32x4, r, value, limit )
		elseif E is Float64 and std.refl.is_valid( std.simd.Float64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdFindLast( std.simd.Float64x4, r, value, limit )
			endif
			return __AlgoSimdFindLast( std.simd.Float64x2, r, value, limit )
		endif
	endif
	for i = limit - 1 to -1 step -1
		if __AlgoEq( r[i], value ) then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdFindFirstOf( Vec as Type const, readonly r, readonly needles, start as Int64 ) as Optional( of Int64 )
	var n = r.size( )
	var nlen = needles.size( )
	var i = start
	var zero as Vec
	readonly var w = std.simd.lanes( zero )
	while i <= n - w
		var chunk = Vec( r, i )
		var hits = chunk = Vec( needles[0] )
		for j = 1 to nlen
			hits = hits or ( chunk = Vec( needles[j] ) )
		next
		var mask = std.simd.bits( hits ) as UInt64
		if mask <> 0u then
			return std.some( i + mask.count_trailing_zeros( ) )
		endif
		i = i + w
	wend
	while i < n
		for j = 0 to nlen
			if r[i] = needles[j] then
				return std.some( i )
			endif
		next
		i = i + 1
	wend
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdFindFirstOfBytes( Vec as Type const, readonly r, readonly needles, start as Int64 ) as Optional( of Int64 )
	var n = r.size( )
	var nlen = needles.size( )
	var i = start
	var zero as Vec
	readonly var w = std.simd.lanes( zero )
	while i <= n - w
		var chunk = Vec( r, i )
		var hits = chunk = Vec( needles[0] as UInt8 )
		for j = 1 to nlen
			hits = hits or ( chunk = Vec( needles[j] as UInt8 ) )
		next
		var mask = std.simd.bits( hits ) as UInt64
		if mask <> 0u then
			return std.some( i + mask.count_trailing_zeros( ) )
		endif
		i = i + w
	wend
	while i < n
		var cur = r[i] as UInt8
		for j = 0 to nlen
			if cur = ( needles[j] as UInt8 ) then
				return std.some( i )
			endif
		next
		i = i + 1
	wend
	return Optional( of Int64 )( )
endfunction

function __AlgoSimdMismatchAt( Vec as Type const, readonly a, a_off as Int64, readonly b, b_off as Int64, n as Int64 ) as Int64
	var i = 0 as Int64
	var zero as Vec
	readonly var w = std.simd.lanes( zero )
	while i <= n - w
		var diff = std.simd.bits( not ( Vec( a, a_off + i ) = Vec( b, b_off + i ) ) ) as UInt64
		if diff <> 0u then
			return i + diff.count_trailing_zeros( )
		endif
		i = i + w
	wend
	while i < n
		if not __AlgoEq( a[a_off + i], b[b_off + i] ) then
			return i
		endif
		i = i + 1
	wend
	return -1
endfunction

function __AlgoSimdAdjacentFind( Vec as Type const, readonly r ) as Optional( of Int64 )
	var n = r.size( )
	if n <= 1 then
		return Optional( of Int64 )( )
	endif
	var i = 0 as Int64
	var zero as Vec
	readonly var w = std.simd.lanes( zero )
	var limit = n - 1
	while i <= limit - w
		var mask = std.simd.bits( Vec( r, i ) = Vec( r, i + 1 ) ) as UInt64
		if mask <> 0u then
			return std.some( i + mask.count_trailing_zeros( ) )
		endif
		i = i + w
	wend
	while i < limit
		if __AlgoEq( r[i], r[i + 1] ) then
			return std.some( i )
		endif
		i = i + 1
	wend
	return Optional( of Int64 )( )
endfunction

function __AlgoMismatchRangeAt( readonly a, a_off as Int64, readonly b, b_off as Int64, n as Int64 ) as Int64
	alias RA = std.refl.typeof( a )
	alias RB = std.refl.typeof( b )
	alias EA = std.refl.typeof( a[0] )
	alias EB = std.refl.typeof( b[0] )
	if EA is EB then
		if ( EA is UInt8 or EA is Byte or EA is Char8 ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.UInt8x32, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.UInt8x16, a, a_off, b, b_off, n )
		elseif EA is Int8 and std.refl.is_valid( std.simd.Int8x16( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Int8x16( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Int8x32, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Int8x16, a, a_off, b, b_off, n )
		elseif EA is Int16 and std.refl.is_valid( std.simd.Int16x8( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Int16x8( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Int16x16, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Int16x8, a, a_off, b, b_off, n )
		elseif EA is UInt16 and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.UInt16x16, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.UInt16x8, a, a_off, b, b_off, n )
		elseif EA is Int32 and std.refl.is_valid( std.simd.Int32x4( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Int32x4( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Int32x8, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Int32x4, a, a_off, b, b_off, n )
		elseif EA is UInt32 and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.UInt32x8, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.UInt32x4, a, a_off, b, b_off, n )
		elseif EA is Int64 and std.refl.is_valid( std.simd.Int64x2( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Int64x2( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Int64x4, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Int64x2, a, a_off, b, b_off, n )
		elseif EA is UInt64 and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.UInt64x4, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.UInt64x2, a, a_off, b, b_off, n )
		elseif EA is Float32 and std.refl.is_valid( std.simd.Float32x4( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Float32x4( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Float32x8, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Float32x4, a, a_off, b, b_off, n )
		elseif EA is Float64 and std.refl.is_valid( std.simd.Float64x2( std.refl.value( RA ), 0 ) ) and std.refl.is_valid( std.simd.Float64x2( std.refl.value( RB ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdMismatchAt( std.simd.Float64x4, a, a_off, b, b_off, n )
			endif
			return __AlgoSimdMismatchAt( std.simd.Float64x2, a, a_off, b, b_off, n )
		endif
	endif
	for i = 0 to n
		if not __AlgoEq( a[a_off + i], b[b_off + i] ) then
			return i
		endif
	next
	return -1
endfunction

function __AlgoReverseRange( of T )( dest as MutableView( of T ), first as Int64, last as Int64 )
	var lo = first
	var hi = last - 1
	while lo < hi
		std.swap( dest[lo], dest[hi] )
		lo = lo + 1
		hi = hi - 1
	wend
endfunction

function __AlgoSiftDown( of T, F )( dest as MutableView( of T ), first as Int64, start as Int64, count as Int64, before as F )
	var root = start
	while root * 2 + 1 < count
		var child = root * 2 + 1
		if child + 1 < count and before( dest[first + child], dest[first + child + 1] ) then
			child = child + 1
		endif
		if not before( dest[first + root], dest[first + child] ) then
			return
		endif
		std.swap( dest[first + root], dest[first + child] )
		root = child
	wend
endfunction

function __AlgoHeapSort( of T, F )( dest as MutableView( of T ), first as Int64, last as Int64, readonly before as F )
	var count = last - first
	for root = count / 2 - 1 to -1 step -1
		__AlgoSiftDown( dest, first, root, count, before )
	next
	for n = count - 1 to 0 step -1
		std.swap( dest[first], dest[first + n] )
		__AlgoSiftDown( dest, first, 0, n, before )
	next
endfunction

function __AlgoQuickSort( of T, F )( dest as MutableView( of T ), first as Int64, last as Int64, limit as Int64, before as F )
	var begin = first
	var finish = last
	var remaining = limit
	while finish - begin > 16
		if remaining = 0 then
			__AlgoHeapSort( dest, begin, finish, before )
			return
		endif
		remaining = remaining - 1
		var low = begin + 1
		var middle = begin + ( finish - begin ) / 2
		var high = finish - 1
		if before( dest[middle], dest[low] ) then
			std.swap( low, middle )
		endif
		if before( dest[high], dest[middle] ) then
			middle = high
			if before( dest[middle], dest[low] ) then
				middle = low
			endif
		endif
		std.swap( dest[begin], dest[middle] )
		var i = begin + 1
		var j = finish - 1
		loop
			while i <= j and before( dest[i], dest[begin] )
				i = i + 1
			wend
			while i <= j and before( dest[begin], dest[j] )
				j = j - 1
			wend
			if i >= j then
				break
			endif
			std.swap( dest[i], dest[j] )
			i = i + 1
			j = j - 1
		endloop
		if j > begin then
			std.swap( dest[begin], dest[j] )
		endif
		if j - begin < finish - j then
			__AlgoQuickSort( dest, begin, j, remaining, before )
			begin = j + 1
		else
			__AlgoQuickSort( dest, j + 1, finish, remaining, before )
			finish = j
		endif
	wend
	for i = begin + 1 to finish
		var at = i
		while at > begin and before( dest[at], dest[at - 1] )
			std.swap( dest[at], dest[at - 1] )
			at = at - 1
		wend
	next
endfunction

function __AlgoIntroSelect( of T, F )( dest as MutableView( of T ), first as Int64, nth as Int64, last as Int64, limit as Int64, before as F )
	var begin = first
	var finish = last
	var remaining = limit
	while finish - begin > 16
		if remaining = 0 then
			__AlgoHeapSort( dest, begin, finish, before )
			return
		endif
		remaining = remaining - 1
		var low = begin + 1
		var middle = begin + ( finish - begin ) / 2
		var high = finish - 1
		if before( dest[middle], dest[low] ) then
			std.swap( low, middle )
		endif
		if before( dest[high], dest[middle] ) then
			middle = high
			if before( dest[middle], dest[low] ) then
				middle = low
			endif
		endif
		std.swap( dest[begin], dest[middle] )
		var i = begin + 1
		var j = finish - 1
		loop
			while i <= j and before( dest[i], dest[begin] )
				i = i + 1
			wend
			while i <= j and before( dest[begin], dest[j] )
				j = j - 1
			wend
			if i >= j then
				break
			endif
			std.swap( dest[i], dest[j] )
			i = i + 1
			j = j - 1
		endloop
		if j > begin then
			std.swap( dest[begin], dest[j] )
		endif
		if nth = j then
			return
		elseif nth < j then
			finish = j
		else
			begin = j + 1
		endif
	wend
	for i = begin + 1 to finish
		var at = i
		while at > begin and before( dest[at], dest[at - 1] )
			std.swap( dest[at], dest[at - 1] )
			at = at - 1
		wend
	next
endfunction

function __AlgoInplaceMerge( of T, F )( dest as MutableView( of T ), first as Int64, middle as Int64, last as Int64, before as F )
	if first = middle or middle = last then
		return
	endif
	if last - first = 2 then
		if before( dest[middle], dest[first] ) then
			std.swap( dest[first], dest[middle] )
		endif
		return
	endif
	var first_cut = 0 as Int64
	var second_cut = 0 as Int64
	if middle - first >= last - middle then
		first_cut = first + ( middle - first ) / 2
		' lower_bound in [middle, last) for dest[first_cut]
		var lo = middle
		var count = last - middle
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if before( dest[mid], dest[first_cut] ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		second_cut = lo
	else
		second_cut = middle + ( last - middle ) / 2
		' upper_bound in [first, middle) for dest[second_cut]
		var lo = first
		var count = middle - first
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if not before( dest[second_cut], dest[mid] ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		first_cut = lo
	endif
	if first_cut < middle and middle < second_cut then
		__AlgoReverseRange( dest, first_cut, middle )
		__AlgoReverseRange( dest, middle, second_cut )
		__AlgoReverseRange( dest, first_cut, second_cut )
	endif
	var new_middle = first_cut + ( second_cut - middle )
	__AlgoInplaceMerge( dest, first, first_cut, new_middle, before )
	__AlgoInplaceMerge( dest, new_middle, second_cut, last, before )
endfunction

function __AlgoStablePartition( of T, F )( readonly dest as MutableView( of T ), first as Int64, last as Int64, pred as F ) as Int64
	var len = last - first
	if len = 0 then
		return first
	endif
	if len = 1 then
		if pred( dest[first] ) then
			return first + 1
		endif
		return first
	endif
	var mid = first + len / 2
	var left_split = __AlgoStablePartition( dest, first, mid, pred )
	var right_split = __AlgoStablePartition( dest, mid, last, pred )
	if left_split < mid and mid < right_split then
		__AlgoReverseRange( dest, left_split, mid )
		__AlgoReverseRange( dest, mid, right_split )
		__AlgoReverseRange( dest, left_split, right_split )
	endif
	return left_split + ( right_split - mid )
endfunction

namespace std.algorithm
	' A pair of indices returned by minmax_element and equal_range
	class IndexPair
		var first = 0 as Int64
		var second = 0 as Int64

		function IndexPair( )
		endfunction

		function IndexPair( first as Int64, second as Int64 )
			self.first = first
			self.second = second
		endfunction

		operator as String
			return std.format( "({}, {})", first, second )
		endoperator
	endclass

	' ------------------------------------------------------------------------
	' Predicates and counting
	' ------------------------------------------------------------------------

	function all_of( of F )( readonly r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = 0 to r.size( )
			if not pred( r[i] ) then
				return false
			endif
		next
		return true
	endfunction

	function any_of( of F )( readonly r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = 0 to r.size( )
			if pred( r[i] ) then
				return true
			endif
		next
		return false
	endfunction

	function none_of( of F )( readonly r, readonly pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		return not std.algorithm.any_of( r, pred )
	endfunction

	function count( readonly r, readonly value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] = value )
		var total = 0 as Int64
		for i = 0 to r.size( )
			if r[i] = value then
				total = total + 1
			endif
		next
		return total
	endfunction

	function count_if( of F )( readonly r, pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		var total = 0 as Int64
		for i = 0 to r.size( )
			if pred( r[i] ) then
				total = total + 1
			endif
		next
		return total
	endfunction

	' ------------------------------------------------------------------------
	' Searching
	' ------------------------------------------------------------------------

	function find( readonly r, readonly value, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( value ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		alias R = std.refl.typeof( r )
		alias E = std.refl.typeof( r[0] )
		if std.refl.typeof( value ) is E then
			if ( E is UInt8 or E is Byte or E is Char8 ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindBytes( std.simd.UInt8x32, r, value as UInt8, start )
				endif
				return __AlgoSimdFindBytes( std.simd.UInt8x16, r, value as UInt8, start )
			elseif E is Int8 and std.refl.is_valid( std.simd.Int8x16( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Int8x32, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Int8x16, r, value, start )
			elseif E is Int16 and std.refl.is_valid( std.simd.Int16x8( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Int16x16, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Int16x8, r, value, start )
			elseif E is UInt16 and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.UInt16x16, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.UInt16x8, r, value, start )
			elseif E is Int32 and std.refl.is_valid( std.simd.Int32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Int32x8, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Int32x4, r, value, start )
			elseif E is UInt32 and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.UInt32x8, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.UInt32x4, r, value, start )
			elseif E is Int64 and std.refl.is_valid( std.simd.Int64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Int64x4, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Int64x2, r, value, start )
			elseif E is UInt64 and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.UInt64x4, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.UInt64x2, r, value, start )
			elseif E is Float32 and std.refl.is_valid( std.simd.Float32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Float32x8, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Float32x4, r, value, start )
			elseif E is Float64 and std.refl.is_valid( std.simd.Float64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFind( std.simd.Float64x4, r, value, start )
				endif
				return __AlgoSimdFind( std.simd.Float64x2, r, value, start )
			endif
		endif
		for i = start to r.size( )
			if __AlgoEq( r[i], value ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_if( of F )( readonly r, pred as F, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		for i = start to r.size( )
			if pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_if_not( of F )( readonly r, pred as F, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		for i = start to r.size( )
			if not pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_last( readonly r, readonly value ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( value ) )
		return __AlgoFindLastIn( r, value, r.size( ) )
	endfunction

	function find_last_if( of F )( readonly r, pred as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = r.size( ) - 1 to -1 step -1
			if pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_last_if_not( of F )( readonly r, pred as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = r.size( ) - 1 to -1 step -1
			if not pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_first_of( readonly r, readonly needles, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( needles ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( needles[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		var nlen = needles.size( )
		if nlen = 0 then
			return Optional( of Int64 )( )
		endif
		alias R = std.refl.typeof( r )
		alias E = std.refl.typeof( r[0] )
		if std.refl.typeof( needles[0] ) is E then
			if ( E is UInt8 or E is Byte or E is Char8 ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOfBytes( std.simd.UInt8x32, r, needles, start )
				endif
				return __AlgoSimdFindFirstOfBytes( std.simd.UInt8x16, r, needles, start )
			elseif E is Int8 and std.refl.is_valid( std.simd.Int8x16( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Int8x32, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Int8x16, r, needles, start )
			elseif E is Int16 and std.refl.is_valid( std.simd.Int16x8( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Int16x16, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Int16x8, r, needles, start )
			elseif E is UInt16 and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.UInt16x16, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.UInt16x8, r, needles, start )
			elseif E is Int32 and std.refl.is_valid( std.simd.Int32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Int32x8, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Int32x4, r, needles, start )
			elseif E is UInt32 and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.UInt32x8, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.UInt32x4, r, needles, start )
			elseif E is Int64 and std.refl.is_valid( std.simd.Int64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Int64x4, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Int64x2, r, needles, start )
			elseif E is UInt64 and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.UInt64x4, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.UInt64x2, r, needles, start )
			elseif E is Float32 and std.refl.is_valid( std.simd.Float32x4( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Float32x8, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Float32x4, r, needles, start )
			elseif E is Float64 and std.refl.is_valid( std.simd.Float64x2( std.refl.value( R ), 0 ) ) then
				if std.target.has( "avx2" ) then
					return __AlgoSimdFindFirstOf( std.simd.Float64x4, r, needles, start )
				endif
				return __AlgoSimdFindFirstOf( std.simd.Float64x2, r, needles, start )
			endif
		endif
		for i = start to r.size( )
			for j = 0 to nlen
				if __AlgoEq( r[i], needles[j] ) then
					return std.some( i )
				endif
			next
		next
		return Optional( of Int64 )( )
	endfunction

	function find_first_of( of F )( readonly r, readonly needles, eq as F, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( needles ) ) and std.refl.is_valid( not std.refl.value( F )( r[0], needles[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		var nlen = needles.size( )
		if nlen = 0 then
			return Optional( of Int64 )( )
		endif
		for i = start to r.size( )
			for j = 0 to nlen
				if eq( r[i], needles[j] ) then
					return std.some( i )
				endif
			next
		next
		return Optional( of Int64 )( )
	endfunction

	function contains( readonly r, readonly value ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( value ) )
		return std.algorithm.find( r, value ).has_value( )
	endfunction

	function contains_if( of F )( readonly r, readonly pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		return std.algorithm.find_if( r, pred ).has_value( )
	endfunction

	function adjacent_find( readonly r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( r[0] ) )
		alias R = std.refl.typeof( r )
		alias E = std.refl.typeof( r[0] )
		if ( E is UInt8 or E is Byte or E is Char8 ) and std.refl.is_valid( std.simd.UInt8x16( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.UInt8x32, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.UInt8x16, r )
		elseif E is Int8 and std.refl.is_valid( std.simd.Int8x16( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Int8x32, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Int8x16, r )
		elseif E is Int16 and std.refl.is_valid( std.simd.Int16x8( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Int16x16, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Int16x8, r )
		elseif E is UInt16 and std.refl.is_valid( std.simd.UInt16x8( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.UInt16x16, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.UInt16x8, r )
		elseif E is Int32 and std.refl.is_valid( std.simd.Int32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Int32x8, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Int32x4, r )
		elseif E is UInt32 and std.refl.is_valid( std.simd.UInt32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.UInt32x8, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.UInt32x4, r )
		elseif E is Int64 and std.refl.is_valid( std.simd.Int64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Int64x4, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Int64x2, r )
		elseif E is UInt64 and std.refl.is_valid( std.simd.UInt64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.UInt64x4, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.UInt64x2, r )
		elseif E is Float32 and std.refl.is_valid( std.simd.Float32x4( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Float32x8, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Float32x4, r )
		elseif E is Float64 and std.refl.is_valid( std.simd.Float64x2( std.refl.value( R ), 0 ) ) then
			if std.target.has( "avx2" ) then
				return __AlgoSimdAdjacentFind( std.simd.Float64x4, r )
			endif
			return __AlgoSimdAdjacentFind( std.simd.Float64x2, r )
		endif
		var n = r.size( )
		for i = 0 to n - 1
			if __AlgoEq( r[i], r[i + 1] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function adjacent_find( of F )( readonly r, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		for i = 0 to n - 1
			if eq( r[i], r[i + 1] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function search( readonly haystack, readonly needle ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and __AlgoCanEq( std.refl.typeof( haystack[0] ), std.refl.typeof( needle[0] ) )
		var hlen = haystack.size( )
		var nlen = needle.size( )
		if nlen = 0 then
			return std.some( 0 as Int64 )
		endif
		if nlen > hlen then
			return Optional( of Int64 )( )
		endif
		var first = needle[0]
		if nlen = 1 then
			return std.algorithm.find( haystack, first )
		endif
		var limit = hlen - nlen + 1
		var pos = 0 as Int64
		while pos < limit
			var found = std.algorithm.find( haystack, first, pos )
			if not found.has_value( ) then
				return Optional( of Int64 )( )
			endif
			var at = found.value( )
			if at >= limit then
				return Optional( of Int64 )( )
			endif
			if __AlgoMismatchRangeAt( haystack, at + 1, needle, 1, nlen - 1 ) < 0 then
				return std.some( at )
			endif
			pos = at + 1
		wend
		return Optional( of Int64 )( )
	endfunction

	function search( of F )( readonly haystack, readonly needle, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and std.refl.is_valid( not std.refl.value( F )( haystack[0], needle[0] ) )
		var hlen = haystack.size( )
		var nlen = needle.size( )
		if nlen = 0 then
			return std.some( 0 as Int64 )
		endif
		if nlen > hlen then
			return Optional( of Int64 )( )
		endif
		var limit = hlen - nlen + 1
		for i = 0 to limit
			var matched = true
			for j = 0 to nlen
				if not eq( haystack[i + j], needle[j] ) then
					matched = false
					break
				endif
			next
			if matched then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_end( readonly haystack, readonly needle ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and __AlgoCanEq( std.refl.typeof( haystack[0] ), std.refl.typeof( needle[0] ) )
		var hlen = haystack.size( )
		var nlen = needle.size( )
		if nlen = 0 then
			return std.some( hlen )
		endif
		if nlen > hlen then
			return Optional( of Int64 )( )
		endif
		var first = needle[0]
		if nlen = 1 then
			return __AlgoFindLastIn( haystack, first, hlen )
		endif
		var limit = hlen - nlen + 1
		while limit > 0
			var found = __AlgoFindLastIn( haystack, first, limit )
			if not found.has_value( ) then
				return Optional( of Int64 )( )
			endif
			var at = found.value( )
			if __AlgoMismatchRangeAt( haystack, at + 1, needle, 1, nlen - 1 ) < 0 then
				return std.some( at )
			endif
			limit = at
		wend
		return Optional( of Int64 )( )
	endfunction

	function find_end( of F )( readonly haystack, readonly needle, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and std.refl.is_valid( not std.refl.value( F )( haystack[0], needle[0] ) )
		var hlen = haystack.size( )
		var nlen = needle.size( )
		if nlen = 0 then
			return std.some( hlen )
		endif
		if nlen > hlen then
			return Optional( of Int64 )( )
		endif
		for i = hlen - nlen to -1 step -1
			var matched = true
			for j = 0 to nlen
				if not eq( haystack[i + j], needle[j] ) then
					matched = false
					break
				endif
			next
			if matched then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function starts_with( readonly r, readonly prefix ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( prefix ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( prefix[0] ) )
		var plen = prefix.size( )
		if plen > r.size( ) then
			return false
		endif
		return __AlgoMismatchRangeAt( r, 0, prefix, 0, plen ) < 0
	endfunction

	function ends_with( readonly r, readonly suffix ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( suffix ) ) and __AlgoCanEq( std.refl.typeof( r[0] ), std.refl.typeof( suffix[0] ) )
		var rlen = r.size( )
		var slen = suffix.size( )
		if slen > rlen then
			return false
		endif
		return __AlgoMismatchRangeAt( r, rlen - slen, suffix, 0, slen ) < 0
	endfunction

	' ------------------------------------------------------------------------
	' Comparisons and extrema
	' ------------------------------------------------------------------------

	function equal( readonly a, readonly b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoCanEq( std.refl.typeof( a[0] ), std.refl.typeof( b[0] ) )
		var n = a.size( )
		if n <> b.size( ) then
			return false
		endif
		return __AlgoMismatchRangeAt( a, 0, b, 0, n ) < 0
	endfunction

	function equal( of F )( readonly a, readonly b, eq as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) )
		var n = a.size( )
		if n <> b.size( ) then
			return false
		endif
		for i = 0 to n
			if not eq( a[i], b[i] ) then
				return false
			endif
		next
		return true
	endfunction

	function mismatch( readonly a, readonly b ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoCanEq( std.refl.typeof( a[0] ), std.refl.typeof( b[0] ) )
		var n = std.math.min( a.size( ), b.size( ) )
		var diff = __AlgoMismatchRangeAt( a, 0, b, 0, n )
		if diff >= 0 then
			return std.some( diff )
		endif
		if a.size( ) <> b.size( ) then
			return std.some( n )
		endif
		return Optional( of Int64 )( )
	endfunction

	function mismatch( of F )( readonly a, readonly b, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) )
		var n = std.math.min( a.size( ), b.size( ) )
		for i = 0 to n
			if not eq( a[i], b[i] ) then
				return std.some( i )
			endif
		next
		if a.size( ) <> b.size( ) then
			return std.some( n )
		endif
		return Optional( of Int64 )( )
	endfunction

	function lexicographical_compare( readonly a, readonly b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		var n = std.math.min( a.size( ), b.size( ) )
		for i = 0 to n
			if a[i] < b[i] then
				return true
			endif
			if b[i] < a[i] then
				return false
			endif
		next
		return a.size( ) < b.size( )
	endfunction

	function lexicographical_compare( of F )( readonly a, readonly b, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var n = std.math.min( a.size( ), b.size( ) )
		for i = 0 to n
			if before( a[i], b[i] ) then
				return true
			endif
			if before( b[i], a[i] ) then
				return false
			endif
		next
		return a.size( ) < b.size( )
	endfunction

	function min_element( readonly r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.min_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function min_element( of F )( readonly r, before as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		if n = 0 then
			return Optional( of Int64 )( )
		endif
		var best = 0 as Int64
		for i = 1 to n
			if before( r[i], r[best] ) then
				best = i
			endif
		next
		return std.some( best )
	endfunction

	function max_element( readonly r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.max_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function max_element( of F )( readonly r, before as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		if n = 0 then
			return Optional( of Int64 )( )
		endif
		var best = 0 as Int64
		for i = 1 to n
			if before( r[best], r[i] ) then
				best = i
			endif
		next
		return std.some( best )
	endfunction

	function minmax_element( readonly r ) as Optional( of std.algorithm.IndexPair ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.minmax_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function minmax_element( of F )( readonly r, before as F ) as Optional( of std.algorithm.IndexPair ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		if n = 0 then
			return Optional( of std.algorithm.IndexPair )( )
		endif
		var lo = 0 as Int64
		var hi = 0 as Int64
		for i = 1 to n
			if before( r[i], r[lo] ) then
				lo = i
			endif
			if not before( r[i], r[hi] ) then
				hi = i
			endif
		next
		return std.some( std.algorithm.IndexPair( lo, hi ) )
	endfunction

	function clamp( of T )( readonly value as T, readonly lo as T, readonly hi as T ) as T where __has_less( T )
		Pre( not ( hi < lo ), "clamp high bound is less than low bound" )
		if value < lo then
			return lo
		elseif hi < value then
			return hi
		endif
		return value
	endfunction

	function clamp( of T, F )( readonly value as T, readonly lo as T, readonly hi as T, before as F ) as T where __orders( F, T )
		Pre( not before( hi, lo ), "clamp high bound is less than low bound" )
		if before( value, lo ) then
			return lo
		elseif before( hi, value ) then
			return hi
		endif
		return value
	endfunction

	' ------------------------------------------------------------------------
	' Sorted-range queries and binary search
	' ------------------------------------------------------------------------

	function is_sorted_until( readonly r ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function is_sorted_until( of F )( readonly r, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		for i = 1 to n
			if before( r[i], r[i - 1] ) then
				return i
			endif
		next
		return n
	endfunction

	function is_sorted( readonly r ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r ) = r.size( )
	endfunction

	function is_sorted( of F )( readonly r, readonly before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r, before ) = r.size( )
	endfunction

	function lower_bound( readonly r, readonly value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] < value )
		var lo = 0 as Int64
		var count = r.size( )
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if r[mid] < value then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		return lo
	endfunction

	function lower_bound( of F )( readonly r, readonly value, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( not std.refl.value( F )( r[0], value ) )
		var lo = 0 as Int64
		var count = r.size( )
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if before( r[mid], value ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		return lo
	endfunction

	function upper_bound( readonly r, readonly value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( value < r[0] )
		var lo = 0 as Int64
		var count = r.size( )
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if not ( value < r[mid] ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		return lo
	endfunction

	function upper_bound( of F )( readonly r, readonly value, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( not std.refl.value( F )( value, r[0] ) )
		var lo = 0 as Int64
		var count = r.size( )
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if not before( value, r[mid] ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		return lo
	endfunction

	function equal_range( readonly r, readonly value ) as std.algorithm.IndexPair where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] < value ) and std.refl.is_valid( value < r[0] )
		return std.algorithm.IndexPair( std.algorithm.lower_bound( r, value ), std.algorithm.upper_bound( r, value ) )
	endfunction

	function equal_range( of F )( readonly r, readonly value, readonly before as F ) as std.algorithm.IndexPair where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( not std.refl.value( F )( r[0], value ) ) and std.refl.is_valid( not std.refl.value( F )( value, r[0] ) )
		return std.algorithm.IndexPair( std.algorithm.lower_bound( r, value, before ), std.algorithm.upper_bound( r, value, before ) )
	endfunction

	function binary_search( readonly r, readonly value ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] < value ) and std.refl.is_valid( value < r[0] )
		var pos = std.algorithm.lower_bound( r, value )
		return pos < r.size( ) and not ( value < r[pos] )
	endfunction

	function binary_search( of F )( readonly r, readonly value, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( not std.refl.value( F )( r[0], value ) ) and std.refl.is_valid( not std.refl.value( F )( value, r[0] ) )
		var pos = std.algorithm.lower_bound( r, value, before )
		return pos < r.size( ) and not before( value, r[pos] )
	endfunction

	' ------------------------------------------------------------------------
	' Partitioning queries
	' ------------------------------------------------------------------------

	function is_partitioned( of F )( readonly r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		var i = 0 as Int64
		while i < n and pred( r[i] )
			i = i + 1
		wend
		while i < n
			if pred( r[i] ) then
				return false
			endif
			i = i + 1
		wend
		return true
	endfunction

	function partition_point( of F )( readonly r, pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		var lo = 0 as Int64
		var count = r.size( )
		while count > 0
			var step_n = count / 2
			var mid = lo + step_n
			if pred( r[mid] ) then
				lo = mid + 1
				count = count - step_n - 1
			else
				count = step_n
			endif
		wend
		return lo
	endfunction

	' ------------------------------------------------------------------------
	' In-place mutating and rearranging algorithms
	' ------------------------------------------------------------------------

	function fill( of T )( dest as MutableView( of T ), readonly value ) where std.refl.is_valid( dest[0] = value )
		for i = 0 to dest.size( )
			dest[i] = value
		next
	endfunction

	function fill( dest mutable, readonly value ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = value )
		std.algorithm.fill( dest.mutable_view( ), value )
	endfunction

	function iota( of T )( dest as MutableView( of T ), readonly start ) where std.refl.is_valid( dest[0] = start ) and std.refl.is_valid( start + 1 )
		var cur = start
		for i = 0 to dest.size( )
			dest[i] = cur
			cur = cur + 1
		next
	endfunction

	function iota( dest mutable, readonly start ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = start ) and std.refl.is_valid( start + 1 )
		std.algorithm.iota( dest.mutable_view( ), start )
	endfunction

	function generate( of T, F )( dest as MutableView( of T ), gen as F ) where __AlgoGenerates( F, std.refl.typeof( dest[0] ) )
		for i = 0 to dest.size( )
			dest[i] = gen( )
		next
	endfunction

	function generate( of F )( dest mutable, readonly gen as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoGenerates( F, std.refl.typeof( dest[0] ) )
		std.algorithm.generate( dest.mutable_view( ), gen )
	endfunction

	function transform( of T, F )( dest as MutableView( of T ), fn as F ) where __AlgoTransforms( F, std.refl.typeof( dest[0] ) )
		for i = 0 to dest.size( )
			dest[i] = fn( dest[i] )
		next
	endfunction

	function transform( of F )( dest mutable, readonly fn as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoTransforms( F, std.refl.typeof( dest[0] ) )
		std.algorithm.transform( dest.mutable_view( ), fn )
	endfunction

	function transform( of T, F )( readonly src, dest as MutableView( of T ), fn as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoTransforms( F, std.refl.typeof( src[0] ) )
		Pre( dest.size( ) >= src.size( ), "transform destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		for i = 0 to n
			dest[i] = fn( src[i] )
		next
		return n
	endfunction

	function transform( of F )( readonly src, dest mutable, readonly fn as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoTransforms( F, std.refl.typeof( src[0] ) )
		return std.algorithm.transform( src, dest.mutable_view( ), fn )
	endfunction

	function copy( of T )( readonly src, dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] )
		Pre( dest.size( ) >= src.size( ), "copy destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		for i = 0 to n
			dest[i] = src[i]
		next
		return n
	endfunction

	function copy( readonly src, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] )
		return std.algorithm.copy( src, dest.mutable_view( ) )
	endfunction

	function copy_backward( of T )( readonly src, dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] )
		Pre( dest.size( ) >= src.size( ), "copy_backward destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		var offset = dest.size( ) - n
		for i = n - 1 to -1 step -1
			dest[offset + i] = src[i]
		next
		return n
	endfunction

	function copy_backward( readonly src, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] )
		return std.algorithm.copy_backward( src, dest.mutable_view( ) )
	endfunction

	function copy_if( of T, F )( readonly src, dest as MutableView( of T ), pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __tests( F, std.refl.typeof( src[0] ) ) and std.refl.is_valid( dest[0] = src[0] )
		var out = 0 as Int64
		var cap = dest.size( )
		for i = 0 to src.size( )
			if pred( src[i] ) then
				if out >= cap then
					precondition_violation( std.format( "copy_if destination size {} is too small", cap ) )
				endif
				dest[out] = src[i]
				out = out + 1
			endif
		next
		return out
	endfunction

	function copy_if( of F )( readonly src, dest mutable, readonly pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( src[0] ) ) and std.refl.is_valid( dest[0] = src[0] )
		return std.algorithm.copy_if( src, dest.mutable_view( ), pred )
	endfunction

	function swap_ranges( of A, B )( a as MutableView( of A ), b as MutableView( of B ) ) where std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		Pre( a.size( ) = b.size( ), "swap_ranges sizes {} and {} do not match", a.size( ), b.size( ) )
		for i = 0 to a.size( )
			std.swap( a[i], b[i] )
		next
	endfunction

	function swap_ranges( of A )( readonly a as MutableView( of A ), b mutable ) where __AlgoIsWritableContainer( std.refl.typeof( b ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a, b.mutable_view( ) )
	endfunction

	function swap_ranges( of B )( a mutable, readonly b as MutableView( of B ) ) where __AlgoIsWritableContainer( std.refl.typeof( a ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a.mutable_view( ), b )
	endfunction

	function swap_ranges( a mutable, b mutable ) where __AlgoIsWritableContainer( std.refl.typeof( a ) ) and __AlgoIsWritableContainer( std.refl.typeof( b ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a.mutable_view( ), b.mutable_view( ) )
	endfunction

	function replace( of T )( dest as MutableView( of T ), readonly old_val, readonly new_val ) where std.refl.is_valid( dest[0] = old_val ) and std.refl.is_valid( dest[0] = new_val )
		for i = 0 to dest.size( )
			if dest[i] = old_val then
				dest[i] = new_val
			endif
		next
	endfunction

	function replace( dest mutable, readonly old_val, readonly new_val ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = old_val ) and std.refl.is_valid( dest[0] = new_val )
		std.algorithm.replace( dest.mutable_view( ), old_val, new_val )
	endfunction

	function replace_if( of T, F )( dest as MutableView( of T ), pred as F, readonly new_val ) where __tests( F, std.refl.typeof( dest[0] ) ) and std.refl.is_valid( dest[0] = new_val )
		for i = 0 to dest.size( )
			if pred( dest[i] ) then
				dest[i] = new_val
			endif
		next
	endfunction

	function replace_if( of F )( dest mutable, readonly pred as F, readonly new_val ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) ) and std.refl.is_valid( dest[0] = new_val )
		std.algorithm.replace_if( dest.mutable_view( ), pred, new_val )
	endfunction

	function reverse( of T )( readonly dest as MutableView( of T ) )
		__AlgoReverseRange( dest, 0, dest.size( ) )
	endfunction

	function reverse( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		std.algorithm.reverse( dest.mutable_view( ) )
	endfunction

	function rotate_left( of T )( readonly dest as MutableView( of T ), n as Int64 )
		Pre( n >= 0, "rotate_left count {} is negative", n )
		var len = dest.size( )
		if len <= 1 then
			return
		endif
		var k = n % len
		if k = 0 then
			return
		endif
		__AlgoReverseRange( dest, 0, k )
		__AlgoReverseRange( dest, k, len )
		__AlgoReverseRange( dest, 0, len )
	endfunction

	function rotate_left( dest mutable, n as Int64 ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		std.algorithm.rotate_left( dest.mutable_view( ), n )
	endfunction

	function rotate_right( of T )( readonly dest as MutableView( of T ), n as Int64 )
		Pre( n >= 0, "rotate_right count {} is negative", n )
		var len = dest.size( )
		if len <= 1 then
			return
		endif
		var k = n % len
		if k = 0 then
			return
		endif
		std.algorithm.rotate_left( dest, len - k )
	endfunction

	function rotate_right( dest mutable, n as Int64 ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		std.algorithm.rotate_right( dest.mutable_view( ), n )
	endfunction

	function partition( of T, F )( dest as MutableView( of T ), pred as F ) as Int64 where __tests( F, std.refl.typeof( dest[0] ) )
		var write = 0 as Int64
		var n = dest.size( )
		while write < n and pred( dest[write] )
			write = write + 1
		wend
		for read = write + 1 to n
			if pred( dest[read] ) then
				std.swap( dest[write], dest[read] )
				write = write + 1
			endif
		next
		return write
	endfunction

	function partition( of F )( dest mutable, readonly pred as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.partition( dest.mutable_view( ), pred )
	endfunction

	function remove( of T )( dest as MutableView( of T ), readonly value ) as Int64 where std.refl.is_valid( dest[0] = value )
		var write = 0 as Int64
		var n = dest.size( )
		while write < n and not ( dest[write] = value )
			write = write + 1
		wend
		for read = write + 1 to n
			if not ( dest[read] = value ) then
				std.swap( dest[write], dest[read] )
				write = write + 1
			endif
		next
		return write
	endfunction

	function remove( dest mutable, readonly value ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = value )
		return std.algorithm.remove( dest.mutable_view( ), value )
	endfunction

	function remove_if( of T, F )( dest as MutableView( of T ), pred as F ) as Int64 where __tests( F, std.refl.typeof( dest[0] ) )
		var write = 0 as Int64
		var n = dest.size( )
		while write < n and not pred( dest[write] )
			write = write + 1
		wend
		for read = write + 1 to n
			if not pred( dest[read] ) then
				std.swap( dest[write], dest[read] )
				write = write + 1
			endif
		next
		return write
	endfunction

	function remove_if( of F )( dest mutable, readonly pred as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.remove_if( dest.mutable_view( ), pred )
	endfunction

	function unique( of T )( dest as MutableView( of T ) ) as Int64 where __has_equals( std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return n
		endif
		var write = 0 as Int64
		for read = 1 to n
			if not ( dest[write] = dest[read] ) then
				write = write + 1
				if write <> read then
					std.swap( dest[write], dest[read] )
				endif
			endif
		next
		return write + 1
	endfunction

	function unique( dest mutable ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_equals( std.refl.typeof( dest[0] ) )
		return std.algorithm.unique( dest.mutable_view( ) )
	endfunction

	function unique( of T, F )( dest as MutableView( of T ), eq as F ) as Int64 where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return n
		endif
		var write = 0 as Int64
		for read = 1 to n
			if not eq( dest[write], dest[read] ) then
				write = write + 1
				if write <> read then
					std.swap( dest[write], dest[read] )
				endif
			endif
		next
		return write + 1
	endfunction

	function unique( of F )( dest mutable, readonly eq as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.unique( dest.mutable_view( ), eq )
	endfunction

	' ------------------------------------------------------------------------
	' Sorting
	' ------------------------------------------------------------------------

	function unstable_sort( of T, F )( readonly dest as MutableView( of T ), readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var limit = 0 as Int64
		var n = dest.size( )
		while n > 0
			n = n / 2
			limit = limit + 2
		wend
		__AlgoQuickSort( dest, 0, dest.size( ), limit, before )
	endfunction

	function unstable_sort( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.unstable_sort( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function unstable_sort( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.unstable_sort( dest.mutable_view( ) )
	endfunction

	function unstable_sort( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.unstable_sort( dest.mutable_view( ), before )
	endfunction

	function sort( of T, F )( dest as MutableView( of T ), before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		alias Item = std.refl.typeof( dest[0] )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		if __is_plain( Item ) then
			var items = Item[n]
			for i = 0 to n
				items[i] = dest[i]
			next
			items = __merge_sorted( items, before, TRUE )
			for i = 0 to n
				dest[i] = items[i]
			next
		else
			var order = Int64[n]
			for i = 0 to n
				order[i] = i
			next
			order = __merge_sorted( order, function( a as Int64, b as Int64 ) before( dest[a], dest[b] ), FALSE )
			for start = 0 to n
				var at = start
				while order[at] <> start
					var from = order[at]
					std.swap( dest[at], dest[from] )
					order[at] = at
					at = from
				wend
				order[at] = at
			next
		endif
	endfunction

	function sort( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		if __is_integer( std.refl.typeof( dest[0] ) ) then
			std.algorithm.unstable_sort( dest )
		else
			std.algorithm.sort( dest, function( a, b ) __sorts_before( a, b ) )
		endif
	endfunction

	function sort( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.sort( dest.mutable_view( ) )
	endfunction

	function sort( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.sort( dest.mutable_view( ), before )
	endfunction

	' ------------------------------------------------------------------------
	' Selection and partial sorting
	' ------------------------------------------------------------------------

	function nth_element( of T, F )( readonly dest as MutableView( of T ), n as Int64, readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		Pre( n >= 0 and n <= dest.size( ), "nth_element index {} out of range for size {}", n, dest.size( ) )
		var len = dest.size( )
		if len <= 1 or n = len then
			return
		endif
		var limit = 0 as Int64
		var tmp = len
		while tmp > 0
			tmp = tmp / 2
			limit = limit + 2
		wend
		__AlgoIntroSelect( dest, 0, n, len, limit, before )
	endfunction

	function nth_element( of T )( readonly dest as MutableView( of T ), n as Int64 ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.nth_element( dest, n, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function nth_element( dest mutable, n as Int64 ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.nth_element( dest.mutable_view( ), n )
	endfunction

	function nth_element( of F )( dest mutable, n as Int64, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.nth_element( dest.mutable_view( ), n, before )
	endfunction

	function partial_sort( of T, F )( dest as MutableView( of T ), middle as Int64, before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		Pre( middle >= 0 and middle <= dest.size( ), "partial_sort middle {} out of range for size {}", middle, dest.size( ) )
		var len = dest.size( )
		if middle = 0 or len <= 1 then
			return
		endif
		if middle = len then
			std.algorithm.unstable_sort( dest, before )
			return
		endif
		for root = middle / 2 - 1 to -1 step -1
			__AlgoSiftDown( dest, 0, root, middle, before )
		next
		for i = middle to len
			if before( dest[i], dest[0] ) then
				std.swap( dest[0], dest[i] )
				__AlgoSiftDown( dest, 0, 0, middle, before )
			endif
		next
		for n = middle - 1 to 0 step -1
			std.swap( dest[0], dest[n] )
			__AlgoSiftDown( dest, 0, 0, n, before )
		next
	endfunction

	function partial_sort( of T )( readonly dest as MutableView( of T ), middle as Int64 ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.partial_sort( dest, middle, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function partial_sort( dest mutable, middle as Int64 ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.partial_sort( dest.mutable_view( ), middle )
	endfunction

	function partial_sort( of F )( dest mutable, middle as Int64, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.partial_sort( dest.mutable_view( ), middle, before )
	endfunction

	' ------------------------------------------------------------------------
	' Heap operations
	' ------------------------------------------------------------------------

	function is_heap_until( of F )( readonly r, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		for child = 1 to n
			var parent = ( child - 1 ) / 2
			if before( r[parent], r[child] ) then
				return child
			endif
		next
		return n
	endfunction

	function is_heap_until( readonly r ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_heap_until( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function is_heap( of F )( readonly r, readonly before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		return std.algorithm.is_heap_until( r, before ) = r.size( )
	endfunction

	function is_heap( readonly r ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_heap_until( r ) = r.size( )
	endfunction

	function make_heap( of T, F )( readonly dest as MutableView( of T ), readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		for root = n / 2 - 1 to -1 step -1
			__AlgoSiftDown( dest, 0, root, n, before )
		next
	endfunction

	function make_heap( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.make_heap( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function make_heap( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.make_heap( dest.mutable_view( ) )
	endfunction

	function make_heap( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.make_heap( dest.mutable_view( ), before )
	endfunction

	function push_heap( of T, F )( dest as MutableView( of T ), before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		var child = n - 1
		while child > 0
			var parent = ( child - 1 ) / 2
			if not before( dest[parent], dest[child] ) then
				return
			endif
			std.swap( dest[parent], dest[child] )
			child = parent
		wend
	endfunction

	function push_heap( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.push_heap( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function push_heap( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.push_heap( dest.mutable_view( ) )
	endfunction

	function push_heap( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.push_heap( dest.mutable_view( ), before )
	endfunction

	function pop_heap( of T, F )( dest as MutableView( of T ), readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		std.swap( dest[0], dest[n - 1] )
		__AlgoSiftDown( dest, 0, 0, n - 1, before )
	endfunction

	function pop_heap( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.pop_heap( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function pop_heap( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.pop_heap( dest.mutable_view( ) )
	endfunction

	function pop_heap( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.pop_heap( dest.mutable_view( ), before )
	endfunction

	function sort_heap( of T, F )( dest as MutableView( of T ), readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		for last = n - 1 to 0 step -1
			std.swap( dest[0], dest[last] )
			__AlgoSiftDown( dest, 0, 0, last, before )
		next
	endfunction

	function sort_heap( of T )( readonly dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.sort_heap( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function sort_heap( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.sort_heap( dest.mutable_view( ) )
	endfunction

	function sort_heap( of F )( dest mutable, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.sort_heap( dest.mutable_view( ), before )
	endfunction

	' ------------------------------------------------------------------------
	' Sorted merging and set operations
	' ------------------------------------------------------------------------

	function includes( of F )( readonly a, readonly b, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		while j < blen
			if i = alen or before( b[j], a[i] ) then
				return false
			endif
			if not before( a[i], b[j] ) then
				j = j + 1
			endif
			i = i + 1
		wend
		return true
	endfunction

	function includes( readonly a, readonly b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.includes( a, b, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function merge( of T, F )( readonly a, readonly b, dest as MutableView( of T ), before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		Pre( dest.size( ) >= a.size( ) + b.size( ), "merge destination size {} is smaller than {}", dest.size( ), a.size( ) + b.size( ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var out = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		while i < alen and j < blen
			if before( b[j], a[i] ) then
				dest[out] = b[j]
				j = j + 1
			else
				dest[out] = a[i]
				i = i + 1
			endif
			out = out + 1
		wend
		while i < alen
			dest[out] = a[i]
			i = i + 1
			out = out + 1
		wend
		while j < blen
			dest[out] = b[j]
			j = j + 1
			out = out + 1
		wend
		return out
	endfunction

	function merge( of T )( readonly a, readonly b, readonly dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.merge( a, b, dest, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function merge( of F )( readonly a, readonly b, dest mutable, readonly before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		return std.algorithm.merge( a, b, dest.mutable_view( ), before )
	endfunction

	function merge( readonly a, readonly b, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.merge( a, b, dest.mutable_view( ) )
	endfunction

	function inplace_merge( of T, F )( readonly dest as MutableView( of T ), middle as Int64, readonly before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		Pre( middle >= 0 and middle <= dest.size( ), "inplace_merge middle {} out of range for size {}", middle, dest.size( ) )
		__AlgoInplaceMerge( dest, 0, middle, dest.size( ), before )
	endfunction

	function inplace_merge( of T )( readonly dest as MutableView( of T ), middle as Int64 ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.inplace_merge( dest, middle, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function inplace_merge( dest mutable, middle as Int64 ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.inplace_merge( dest.mutable_view( ), middle )
	endfunction

	function inplace_merge( of F )( dest mutable, middle as Int64, readonly before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.inplace_merge( dest.mutable_view( ), middle, before )
	endfunction

	function set_union( of T, F )( readonly a, readonly b, dest as MutableView( of T ), before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var out = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		var cap = dest.size( )
		while i < alen and j < blen
			if out >= cap then
				precondition_violation( std.format( "set_union destination size {} is too small", cap ) )
			endif
			if before( a[i], b[j] ) then
				dest[out] = a[i]
				i = i + 1
			elseif before( b[j], a[i] ) then
				dest[out] = b[j]
				j = j + 1
			else
				dest[out] = a[i]
				i = i + 1
				j = j + 1
			endif
			out = out + 1
		wend
		while i < alen
			if out >= cap then
				precondition_violation( std.format( "set_union destination size {} is too small", cap ) )
			endif
			dest[out] = a[i]
			i = i + 1
			out = out + 1
		wend
		while j < blen
			if out >= cap then
				precondition_violation( std.format( "set_union destination size {} is too small", cap ) )
			endif
			dest[out] = b[j]
			j = j + 1
			out = out + 1
		wend
		return out
	endfunction

	function set_union( of T )( readonly a, readonly b, readonly dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_union( a, b, dest, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function set_union( of F )( readonly a, readonly b, dest mutable, readonly before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		return std.algorithm.set_union( a, b, dest.mutable_view( ), before )
	endfunction

	function set_union( readonly a, readonly b, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_union( a, b, dest.mutable_view( ) )
	endfunction

	function set_intersection( of T, F )( readonly a, readonly b, dest as MutableView( of T ), before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var out = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		var cap = dest.size( )
		while i < alen and j < blen
			if before( a[i], b[j] ) then
				i = i + 1
			elseif before( b[j], a[i] ) then
				j = j + 1
			else
				if out >= cap then
					precondition_violation( std.format( "set_intersection destination size {} is too small", cap ) )
				endif
				dest[out] = a[i]
				out = out + 1
				i = i + 1
				j = j + 1
			endif
		wend
		return out
	endfunction

	function set_intersection( of T )( readonly a, readonly b, readonly dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_intersection( a, b, dest, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function set_intersection( of F )( readonly a, readonly b, dest mutable, readonly before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		return std.algorithm.set_intersection( a, b, dest.mutable_view( ), before )
	endfunction

	function set_intersection( readonly a, readonly b, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_intersection( a, b, dest.mutable_view( ) )
	endfunction

	function set_difference( of T, F )( readonly a, readonly b, dest as MutableView( of T ), before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var out = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		var cap = dest.size( )
		while i < alen and j < blen
			if before( a[i], b[j] ) then
				if out >= cap then
					precondition_violation( std.format( "set_difference destination size {} is too small", cap ) )
				endif
				dest[out] = a[i]
				out = out + 1
				i = i + 1
			elseif before( b[j], a[i] ) then
				j = j + 1
			else
				i = i + 1
				j = j + 1
			endif
		wend
		while i < alen
			if out >= cap then
				precondition_violation( std.format( "set_difference destination size {} is too small", cap ) )
			endif
			dest[out] = a[i]
			out = out + 1
			i = i + 1
		wend
		return out
	endfunction

	function set_difference( of T )( readonly a, readonly b, readonly dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_difference( a, b, dest, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function set_difference( of F )( readonly a, readonly b, dest mutable, readonly before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		return std.algorithm.set_difference( a, b, dest.mutable_view( ), before )
	endfunction

	function set_difference( readonly a, readonly b, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_difference( a, b, dest.mutable_view( ) )
	endfunction

	function set_symmetric_difference( of T, F )( readonly a, readonly b, dest as MutableView( of T ), before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		var i = 0 as Int64
		var j = 0 as Int64
		var out = 0 as Int64
		var alen = a.size( )
		var blen = b.size( )
		var cap = dest.size( )
		while i < alen and j < blen
			if before( a[i], b[j] ) then
				if out >= cap then
					precondition_violation( std.format( "set_symmetric_difference destination size {} is too small", cap ) )
				endif
				dest[out] = a[i]
				out = out + 1
				i = i + 1
			elseif before( b[j], a[i] ) then
				if out >= cap then
					precondition_violation( std.format( "set_symmetric_difference destination size {} is too small", cap ) )
				endif
				dest[out] = b[j]
				out = out + 1
				j = j + 1
			else
				i = i + 1
				j = j + 1
			endif
		wend
		while i < alen
			if out >= cap then
				precondition_violation( std.format( "set_symmetric_difference destination size {} is too small", cap ) )
			endif
			dest[out] = a[i]
			out = out + 1
			i = i + 1
		wend
		while j < blen
			if out >= cap then
				precondition_violation( std.format( "set_symmetric_difference destination size {} is too small", cap ) )
			endif
			dest[out] = b[j]
			out = out + 1
			j = j + 1
		wend
		return out
	endfunction

	function set_symmetric_difference( of T )( readonly a, readonly b, readonly dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_symmetric_difference( a, b, dest, function( x, y ) __sorts_before( x, y ) )
	endfunction

	function set_symmetric_difference( of F )( readonly a, readonly b, dest mutable, readonly before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( b[0], a[0] ) )
		return std.algorithm.set_symmetric_difference( a, b, dest.mutable_view( ), before )
	endfunction

	function set_symmetric_difference( readonly a, readonly b, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = a[0] ) and std.refl.is_valid( dest[0] = b[0] ) and std.refl.is_valid( a[0] < b[0] ) and std.refl.is_valid( b[0] < a[0] )
		return std.algorithm.set_symmetric_difference( a, b, dest.mutable_view( ) )
	endfunction

	' ------------------------------------------------------------------------
	' Numeric reductions and scans
	' ------------------------------------------------------------------------

	function fold( of F )( readonly r, readonly init, fn as F ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCombines( F, std.refl.typeof( init ), std.refl.typeof( r[0] ) )
		var acc = init
		for i = 0 to r.size( )
			acc = fn( acc, r[i] )
		next
		return acc
	endfunction

	function fold_right( of F )( readonly r, readonly init, fn as F ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoCombines( F, std.refl.typeof( r[0] ), std.refl.typeof( init ) )
		var acc = init
		for i = r.size( ) - 1 to -1 step -1
			acc = fn( r[i], acc )
		next
		return acc
	endfunction

	function sum( readonly r, readonly init ) where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( init + r[0] )
		var acc = init
		for i = 0 to r.size( )
			acc = acc + r[i]
		next
		return acc
	endfunction

	function sum( readonly r ) where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] + r[0] )
		alias Item = std.refl.typeof( r[0] )
		var acc as Item
		for i = 0 to r.size( )
			acc = acc + r[i]
		next
		return acc
	endfunction

	function product( readonly r, readonly init ) where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( init * r[0] )
		var acc = init
		for i = 0 to r.size( )
			acc = acc * r[i]
		next
		return acc
	endfunction

	function product( readonly r ) where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.is_valid( r[0] * r[0] )
		alias Item = std.refl.typeof( r[0] )
		var acc = Item( 1 )
		for i = 0 to r.size( )
			acc = acc * r[i]
		next
		return acc
	endfunction

	function inner_product( readonly a, readonly b, readonly init ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( init + a[0] * b[0] )
		Pre( a.size( ) = b.size( ), "inner_product sizes {} and {} do not match", a.size( ), b.size( ) )
		var acc = init
		for i = 0 to a.size( )
			acc = acc + a[i] * b[i]
		next
		return acc
	endfunction

	function inner_product( of F, G )( readonly a, readonly b, readonly init, combine as F, multiply as G ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and __AlgoCombines( G, std.refl.typeof( a[0] ), std.refl.typeof( b[0] ) ) and std.refl.is_valid( std.refl.value( F )( init, std.refl.value( G )( a[0], b[0] ) ) )
		Pre( a.size( ) = b.size( ), "inner_product sizes {} and {} do not match", a.size( ), b.size( ) )
		var acc = init
		for i = 0 to a.size( )
			acc = combine( acc, multiply( a[i], b[i] ) )
		next
		return acc
	endfunction

	function inclusive_scan( of T )( dest as MutableView( of T ) ) where std.refl.is_valid( dest[0] + dest[0] )
		for i = 1 to dest.size( )
			dest[i] = dest[i - 1] + dest[i]
		next
	endfunction

	function inclusive_scan( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] + dest[0] )
		std.algorithm.inclusive_scan( dest.mutable_view( ) )
	endfunction

	function inclusive_scan( of T, F )( dest as MutableView( of T ), op as F ) where __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( dest[0] ) )
		for i = 1 to dest.size( )
			dest[i] = op( dest[i - 1], dest[i] )
		next
	endfunction

	function inclusive_scan( of F )( dest mutable, readonly op as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( dest[0] ) )
		std.algorithm.inclusive_scan( dest.mutable_view( ), op )
	endfunction

	function inclusive_scan( of T )( readonly src, dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] ) and std.refl.is_valid( dest[0] + src[0] )
		Pre( dest.size( ) >= src.size( ), "inclusive_scan destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		if n = 0 then
			return 0
		endif
		dest[0] = src[0]
		for i = 1 to n
			dest[i] = dest[i - 1] + src[i]
		next
		return n
	endfunction

	function inclusive_scan( readonly src, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] ) and std.refl.is_valid( dest[0] + src[0] )
		return std.algorithm.inclusive_scan( src, dest.mutable_view( ) )
	endfunction

	function inclusive_scan( of T, F )( readonly src, dest as MutableView( of T ), op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] ) and __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( src[0] ) )
		Pre( dest.size( ) >= src.size( ), "inclusive_scan destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		if n = 0 then
			return 0
		endif
		dest[0] = src[0]
		for i = 1 to n
			dest[i] = op( dest[i - 1], src[i] )
		next
		return n
	endfunction

	function inclusive_scan( of F )( readonly src, dest mutable, readonly op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] ) and __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( src[0] ) )
		return std.algorithm.inclusive_scan( src, dest.mutable_view( ), op )
	endfunction

	function exclusive_scan( of T )( dest as MutableView( of T ), readonly init ) where std.refl.is_valid( dest[0] = init ) and std.refl.is_valid( init + dest[0] )
		var acc = init
		for i = 0 to dest.size( )
			var cur = dest[i]
			dest[i] = acc
			acc = acc + cur
		next
	endfunction

	function exclusive_scan( dest mutable, readonly init ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = init ) and std.refl.is_valid( init + dest[0] )
		std.algorithm.exclusive_scan( dest.mutable_view( ), init )
	endfunction

	function exclusive_scan( of T, F )( dest as MutableView( of T ), readonly init, op as F ) where std.refl.is_valid( dest[0] = init ) and __AlgoCombines( F, std.refl.typeof( init ), std.refl.typeof( dest[0] ) )
		var acc = init
		for i = 0 to dest.size( )
			var cur = dest[i]
			dest[i] = acc
			acc = op( acc, cur )
		next
	endfunction

	function exclusive_scan( of F )( dest mutable, readonly init, readonly op as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = init ) and __AlgoCombines( F, std.refl.typeof( init ), std.refl.typeof( dest[0] ) )
		std.algorithm.exclusive_scan( dest.mutable_view( ), init, op )
	endfunction

	function exclusive_scan( of T )( readonly src, dest as MutableView( of T ), readonly init ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = init ) and std.refl.is_valid( init + src[0] )
		Pre( dest.size( ) >= src.size( ), "exclusive_scan destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		var acc = init
		for i = 0 to n
			dest[i] = acc
			acc = acc + src[i]
		next
		return n
	endfunction

	function exclusive_scan( readonly src, dest mutable, readonly init ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = init ) and std.refl.is_valid( init + src[0] )
		return std.algorithm.exclusive_scan( src, dest.mutable_view( ), init )
	endfunction

	function exclusive_scan( of T, F )( readonly src, dest as MutableView( of T ), readonly init, op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = init ) and __AlgoCombines( F, std.refl.typeof( init ), std.refl.typeof( src[0] ) )
		Pre( dest.size( ) >= src.size( ), "exclusive_scan destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		var acc = init
		for i = 0 to n
			dest[i] = acc
			acc = op( acc, src[i] )
		next
		return n
	endfunction

	function exclusive_scan( of F )( readonly src, dest mutable, readonly init, readonly op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = init ) and __AlgoCombines( F, std.refl.typeof( init ), std.refl.typeof( src[0] ) )
		return std.algorithm.exclusive_scan( src, dest.mutable_view( ), init, op )
	endfunction

	function adjacent_difference( of T )( dest as MutableView( of T ) ) where std.refl.is_valid( dest[0] - dest[0] )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		var prev = dest[0]
		for i = 1 to n
			var cur = dest[i]
			dest[i] = cur - prev
			prev = cur
		next
	endfunction

	function adjacent_difference( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] - dest[0] )
		std.algorithm.adjacent_difference( dest.mutable_view( ) )
	endfunction

	function adjacent_difference( of T, F )( dest as MutableView( of T ), op as F ) where __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return
		endif
		var prev = dest[0]
		for i = 1 to n
			var cur = dest[i]
			dest[i] = op( cur, prev )
			prev = cur
		next
	endfunction

	function adjacent_difference( of F )( dest mutable, readonly op as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoCombines( F, std.refl.typeof( dest[0] ), std.refl.typeof( dest[0] ) )
		std.algorithm.adjacent_difference( dest.mutable_view( ), op )
	endfunction

	function adjacent_difference( of T )( readonly src, dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] ) and std.refl.is_valid( src[0] - src[0] )
		Pre( dest.size( ) >= src.size( ), "adjacent_difference destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		if n = 0 then
			return 0
		endif
		dest[0] = src[0]
		for i = 1 to n
			dest[i] = src[i] - src[i - 1]
		next
		return n
	endfunction

	function adjacent_difference( readonly src, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] ) and std.refl.is_valid( src[0] - src[0] )
		return std.algorithm.adjacent_difference( src, dest.mutable_view( ) )
	endfunction

	function adjacent_difference( of T, F )( readonly src, dest as MutableView( of T ), op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.is_valid( dest[0] = src[0] ) and __AlgoCombines( F, std.refl.typeof( src[0] ), std.refl.typeof( src[0] ) )
		Pre( dest.size( ) >= src.size( ), "adjacent_difference destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		if n = 0 then
			return 0
		endif
		dest[0] = src[0]
		for i = 1 to n
			dest[i] = op( src[i], src[i - 1] )
		next
		return n
	endfunction

	function adjacent_difference( of F )( readonly src, dest mutable, readonly op as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.is_valid( dest[0] = src[0] ) and __AlgoCombines( F, std.refl.typeof( src[0] ), std.refl.typeof( src[0] ) )
		return std.algorithm.adjacent_difference( src, dest.mutable_view( ), op )
	endfunction

	' ------------------------------------------------------------------------
	' Permutations, shifts, and stable partitioning
	' ------------------------------------------------------------------------

	function next_permutation( of T, F )( dest as MutableView( of T ), before as F ) as Boolean where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return false
		endif
		var i = n - 2
		while i >= 0 and not before( dest[i], dest[i + 1] )
			i = i - 1
		wend
		if i < 0 then
			__AlgoReverseRange( dest, 0, n )
			return false
		endif
		var j = n - 1
		while not before( dest[i], dest[j] )
			j = j - 1
		wend
		std.swap( dest[i], dest[j] )
		__AlgoReverseRange( dest, i + 1, n )
		return true
	endfunction

	function next_permutation( of T )( readonly dest as MutableView( of T ) ) as Boolean where __has_less( std.refl.typeof( dest[0] ) )
		return std.algorithm.next_permutation( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function next_permutation( dest mutable ) as Boolean where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		return std.algorithm.next_permutation( dest.mutable_view( ) )
	endfunction

	function next_permutation( of F )( dest mutable, readonly before as F ) as Boolean where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.next_permutation( dest.mutable_view( ), before )
	endfunction

	function prev_permutation( of T, F )( dest as MutableView( of T ), before as F ) as Boolean where __orders( F, std.refl.typeof( dest[0] ) )
		var n = dest.size( )
		if n <= 1 then
			return false
		endif
		var i = n - 2
		while i >= 0 and not before( dest[i + 1], dest[i] )
			i = i - 1
		wend
		if i < 0 then
			__AlgoReverseRange( dest, 0, n )
			return false
		endif
		var j = n - 1
		while not before( dest[j], dest[i] )
			j = j - 1
		wend
		std.swap( dest[i], dest[j] )
		__AlgoReverseRange( dest, i + 1, n )
		return true
	endfunction

	function prev_permutation( of T )( readonly dest as MutableView( of T ) ) as Boolean where __has_less( std.refl.typeof( dest[0] ) )
		return std.algorithm.prev_permutation( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function prev_permutation( dest mutable ) as Boolean where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		return std.algorithm.prev_permutation( dest.mutable_view( ) )
	endfunction

	function prev_permutation( of F )( dest mutable, readonly before as F ) as Boolean where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.prev_permutation( dest.mutable_view( ), before )
	endfunction

	function is_permutation( of F )( readonly a, readonly b, eq as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.is_valid( not std.refl.value( F )( a[0], a[0] ) )
		var n = a.size( )
		if n <> b.size( ) then
			return false
		endif
		var first = 0 as Int64
		while first < n and eq( a[first], b[first] )
			first = first + 1
		wend
		if first = n then
			return true
		endif
		for i = first to n
			var seen = false
			for prev = first to i
				if eq( a[prev], a[i] ) then
					seen = true
					break
				endif
			next
			if seen then
				continue
			endif
			var count_b = 0 as Int64
			for j = first to n
				if eq( a[i], b[j] ) then
					count_b = count_b + 1
				endif
			next
			if count_b = 0 then
				return false
			endif
			var count_a = 1 as Int64
			for k = i + 1 to n
				if eq( a[i], a[k] ) then
					count_a = count_a + 1
				endif
			next
			if count_a <> count_b then
				return false
			endif
		next
		return true
	endfunction

	function is_permutation( readonly a, readonly b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.is_valid( a[0] = b[0] ) and std.refl.is_valid( a[0] = a[0] )
		return std.algorithm.is_permutation( a, b, function( x, y ) ( x = y ) )
	endfunction

	function shift_left( of T )( dest as MutableView( of T ), n as Int64 ) as Int64
		Pre( n >= 0, "shift_left count {} is negative", n )
		var len = dest.size( )
		if n = 0 then
			return len
		endif
		if n >= len then
			return 0
		endif
		var remaining = len - n
		for i = 0 to remaining
			std.swap( dest[i], dest[i + n] )
		next
		return remaining
	endfunction

	function shift_left( dest mutable, n as Int64 ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		return std.algorithm.shift_left( dest.mutable_view( ), n )
	endfunction

	function shift_right( of T )( dest as MutableView( of T ), n as Int64 ) as Int64
		Pre( n >= 0, "shift_right count {} is negative", n )
		var len = dest.size( )
		if n = 0 then
			return 0
		endif
		if n >= len then
			return len
		endif
		var remaining = len - n
		for i = remaining - 1 to -1 step -1
			std.swap( dest[i], dest[i + n] )
		next
		return n
	endfunction

	function shift_right( dest mutable, n as Int64 ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		return std.algorithm.shift_right( dest.mutable_view( ), n )
	endfunction

	function stable_partition( of T, F )( readonly dest as MutableView( of T ), readonly pred as F ) as Int64 where __tests( F, std.refl.typeof( dest[0] ) )
		return __AlgoStablePartition( dest, 0, dest.size( ), pred )
	endfunction

	function stable_partition( of F )( dest mutable, readonly pred as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.stable_partition( dest.mutable_view( ), pred )
	endfunction

	' ------------------------------------------------------------------------
	' Container-erasing algorithms
	' ------------------------------------------------------------------------

	function erase_if( of F )( container mutable, readonly pred as F ) as Int64 where __AlgoHasEraseIf( std.refl.typeof( container ), F )
		return container.erase_if( pred )
	endfunction

	function erase_if( of F )( container mutable, readonly pred as F ) as Int64 where not __AlgoHasEraseIf( std.refl.typeof( container ), F ) and __AlgoIsErasableSequence( std.refl.typeof( container ) ) and __tests( F, std.refl.typeof( container[0] ) )
		var old_size = container.size( )
		var new_size = std.algorithm.remove_if( container.mutable_view( ), pred )
		if new_size < old_size then
			container.remove( new_size, old_size - new_size )
		endif
		return old_size - new_size
	endfunction

	function erase( container mutable, readonly value ) as Int64 where __AlgoIsErasableSequence( std.refl.typeof( container ) ) and std.refl.is_valid( container[0] = value )
		var old_size = container.size( )
		var new_size = std.algorithm.remove( container.mutable_view( ), value )
		if new_size < old_size then
			container.remove( new_size, old_size - new_size )
		endif
		return old_size - new_size
	endfunction

	function dedup( container mutable ) as Int64 where __AlgoIsErasableSequence( std.refl.typeof( container ) ) and __has_equals( std.refl.typeof( container[0] ) )
		var old_size = container.size( )
		var new_size = std.algorithm.unique( container.mutable_view( ) )
		if new_size < old_size then
			container.remove( new_size, old_size - new_size )
		endif
		return old_size - new_size
	endfunction

	function dedup( of F )( container mutable, readonly eq as F ) as Int64 where __AlgoIsErasableSequence( std.refl.typeof( container ) ) and __orders( F, std.refl.typeof( container[0] ) )
		var old_size = container.size( )
		var new_size = std.algorithm.unique( container.mutable_view( ), eq )
		if new_size < old_size then
			container.remove( new_size, old_size - new_size )
		endif
		return old_size - new_size
	endfunction
endnamespace

operator =( readonly lhs as std.algorithm.IndexPair, readonly rhs as std.algorithm.IndexPair ) precedence 10 as Boolean
	return lhs.first = rhs.first and lhs.second = rhs.second
endoperator

operator <>( readonly lhs as std.algorithm.IndexPair, readonly rhs as std.algorithm.IndexPair ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator
