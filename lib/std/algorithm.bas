' import std.algorithm: generic range algorithms for arrays, fixed arrays,
' View, MutableView, and user containers with size( ) and operator [].

function __AlgoIsMutableViewMatch( of T )( _ as MutableView( of T ) ) as Boolean
	return true
endfunction

function __AlgoIsMutableView( R as Type const ) as Boolean
	return std.refl.valid( __AlgoIsMutableViewMatch( std.refl.value( R ) ) )
endfunction

function __AlgoIsReadable( R as Type const ) as Boolean
	return std.refl.valid( std.refl.value( R ).size( ) + 0 ) and std.refl.valid( std.refl.value( R )[0] )
endfunction

function __AlgoIsWritableContainer( R as Type const ) as Boolean
	return not __AlgoIsMutableView( R ) and __AlgoIsReadable( R )
endfunction

function __AlgoGenerates( F as Type const, E as Type const ) as Boolean
	return std.refl.valid( std.refl.value( F )( ) )
endfunction

function __AlgoTransforms( F as Type const, A as Type const ) as Boolean
	return std.refl.valid( std.refl.value( F )( std.refl.value( A ) ) )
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

function __AlgoHeapSort( of T, F )( dest as MutableView( of T ), first as Int64, last as Int64, before as F )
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

	function all_of( of F )( r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = 0 to r.size( )
			if not pred( r[i] ) then
				return false
			endif
		next
		return true
	endfunction

	function any_of( of F )( r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		for i = 0 to r.size( )
			if pred( r[i] ) then
				return true
			endif
		next
		return false
	endfunction

	function none_of( of F )( r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		return not std.algorithm.any_of( r, pred )
	endfunction

	function count( r, value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] = value )
		var total = 0 as Int64
		for i = 0 to r.size( )
			if r[i] = value then
				total = total + 1
			endif
		next
		return total
	endfunction

	function count_if( of F )( r, pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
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

	function find( r, value, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] = value )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		for i = start to r.size( )
			if r[i] = value then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_if( of F )( r, pred as F, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		for i = start to r.size( )
			if pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function find_if_not( of F )( r, pred as F, start as Int64 = 0 ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		Pre( start >= 0, "start {} out of range for size {}", start, r.size( ) )
		for i = start to r.size( )
			if not pred( r[i] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function contains( r, value ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] = value )
		return std.algorithm.find( r, value ).has_value( )
	endfunction

	function contains_if( of F )( r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
		return std.algorithm.find_if( r, pred ).has_value( )
	endfunction

	function adjacent_find( r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_equals( std.refl.typeof( r[0] ) )
		var n = r.size( )
		for i = 0 to n - 1
			if r[i] = r[i + 1] then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function adjacent_find( of F )( r, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		for i = 0 to n - 1
			if eq( r[i], r[i + 1] ) then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endfunction

	function search( haystack, needle ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and std.refl.valid( haystack[0] = needle[0] )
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
				if not ( haystack[i + j] = needle[j] ) then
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

	function search( of F )( haystack, needle, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( haystack ) ) and __AlgoIsReadable( std.refl.typeof( needle ) ) and std.refl.valid( not std.refl.value( F )( haystack[0], needle[0] ) )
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

	function starts_with( r, prefix ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( prefix ) ) and std.refl.valid( r[0] = prefix[0] )
		var plen = prefix.size( )
		if plen > r.size( ) then
			return false
		endif
		for i = 0 to plen
			if not ( r[i] = prefix[i] ) then
				return false
			endif
		next
		return true
	endfunction

	function ends_with( r, suffix ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __AlgoIsReadable( std.refl.typeof( suffix ) ) and std.refl.valid( r[0] = suffix[0] )
		var rlen = r.size( )
		var slen = suffix.size( )
		if slen > rlen then
			return false
		endif
		var base = rlen - slen
		for i = 0 to slen
			if not ( r[base + i] = suffix[i] ) then
				return false
			endif
		next
		return true
	endfunction

	' ------------------------------------------------------------------------
	' Comparisons and extrema
	' ------------------------------------------------------------------------

	function equal( a, b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( a[0] = b[0] )
		var n = a.size( )
		if n <> b.size( ) then
			return false
		endif
		for i = 0 to n
			if not ( a[i] = b[i] ) then
				return false
			endif
		next
		return true
	endfunction

	function equal( of F )( a, b, eq as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( not std.refl.value( F )( a[0], b[0] ) )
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

	function mismatch( a, b ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( a[0] = b[0] )
		var n = std.math.min( a.size( ), b.size( ) )
		for i = 0 to n
			if not ( a[i] = b[i] ) then
				return std.some( i )
			endif
		next
		if a.size( ) <> b.size( ) then
			return std.some( n )
		endif
		return Optional( of Int64 )( )
	endfunction

	function mismatch( of F )( a, b, eq as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( not std.refl.value( F )( a[0], b[0] ) )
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

	function lexicographical_compare( a, b ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( a[0] < b[0] ) and std.refl.valid( b[0] < a[0] )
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

	function lexicographical_compare( of F )( a, b, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( a ) ) and __AlgoIsReadable( std.refl.typeof( b ) ) and std.refl.valid( not std.refl.value( F )( a[0], b[0] ) ) and std.refl.valid( not std.refl.value( F )( b[0], a[0] ) )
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

	function min_element( r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.min_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function min_element( of F )( r, before as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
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

	function max_element( r ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.max_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function max_element( of F )( r, before as F ) as Optional( of Int64 ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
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

	function minmax_element( r ) as Optional( of std.algorithm.IndexPair ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.minmax_element( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function minmax_element( of F )( r, before as F ) as Optional( of std.algorithm.IndexPair ) where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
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

	' ------------------------------------------------------------------------
	' Sorted-range queries and binary search
	' ------------------------------------------------------------------------

	function is_sorted_until( r ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function is_sorted_until( of F )( r, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		var n = r.size( )
		for i = 1 to n
			if before( r[i], r[i - 1] ) then
				return i
			endif
		next
		return n
	endfunction

	function is_sorted( r ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __has_less( std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r ) = r.size( )
	endfunction

	function is_sorted( of F )( r, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __orders( F, std.refl.typeof( r[0] ) )
		return std.algorithm.is_sorted_until( r, before ) = r.size( )
	endfunction

	function lower_bound( r, value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] < value )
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

	function lower_bound( of F )( r, value, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( not std.refl.value( F )( r[0], value ) )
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

	function upper_bound( r, value ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( value < r[0] )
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

	function upper_bound( of F )( r, value, before as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( not std.refl.value( F )( value, r[0] ) )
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

	function equal_range( r, value ) as std.algorithm.IndexPair where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] < value ) and std.refl.valid( value < r[0] )
		return std.algorithm.IndexPair( std.algorithm.lower_bound( r, value ), std.algorithm.upper_bound( r, value ) )
	endfunction

	function equal_range( of F )( r, value, before as F ) as std.algorithm.IndexPair where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( not std.refl.value( F )( r[0], value ) ) and std.refl.valid( not std.refl.value( F )( value, r[0] ) )
		return std.algorithm.IndexPair( std.algorithm.lower_bound( r, value, before ), std.algorithm.upper_bound( r, value, before ) )
	endfunction

	function binary_search( r, value ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( r[0] < value ) and std.refl.valid( value < r[0] )
		var pos = std.algorithm.lower_bound( r, value )
		return pos < r.size( ) and not ( value < r[pos] )
	endfunction

	function binary_search( of F )( r, value, before as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and std.refl.valid( not std.refl.value( F )( r[0], value ) ) and std.refl.valid( not std.refl.value( F )( value, r[0] ) )
		var pos = std.algorithm.lower_bound( r, value, before )
		return pos < r.size( ) and not before( value, r[pos] )
	endfunction

	' ------------------------------------------------------------------------
	' Partitioning queries
	' ------------------------------------------------------------------------

	function is_partitioned( of F )( r, pred as F ) as Boolean where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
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

	function partition_point( of F )( r, pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( r ) ) and __tests( F, std.refl.typeof( r[0] ) )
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

	function fill( of T )( dest as MutableView( of T ), value ) where std.refl.valid( dest[0] = value )
		for i = 0 to dest.size( )
			dest[i] = value
		next
	endfunction

	function fill( dest mutable, value ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.valid( dest[0] = value )
		std.algorithm.fill( dest.mutable_view( ), value )
	endfunction

	function iota( of T )( dest as MutableView( of T ), start ) where std.refl.valid( dest[0] = start ) and std.refl.valid( start + 1 )
		var cur = start
		for i = 0 to dest.size( )
			dest[i] = cur
			cur = cur + 1
		next
	endfunction

	function iota( dest mutable, start ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.valid( dest[0] = start ) and std.refl.valid( start + 1 )
		std.algorithm.iota( dest.mutable_view( ), start )
	endfunction

	function generate( of T, F )( dest as MutableView( of T ), gen as F ) where __AlgoGenerates( F, std.refl.typeof( dest[0] ) )
		for i = 0 to dest.size( )
			dest[i] = gen( )
		next
	endfunction

	function generate( of F )( dest mutable, gen as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoGenerates( F, std.refl.typeof( dest[0] ) )
		std.algorithm.generate( dest.mutable_view( ), gen )
	endfunction

	function transform( of T, F )( dest as MutableView( of T ), fn as F ) where __AlgoTransforms( F, std.refl.typeof( dest[0] ) )
		for i = 0 to dest.size( )
			dest[i] = fn( dest[i] )
		next
	endfunction

	function transform( of F )( dest mutable, fn as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoTransforms( F, std.refl.typeof( dest[0] ) )
		std.algorithm.transform( dest.mutable_view( ), fn )
	endfunction

	function transform( of T, F )( src, dest as MutableView( of T ), fn as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoTransforms( F, std.refl.typeof( src[0] ) )
		Pre( dest.size( ) >= src.size( ), "transform destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		for i = 0 to n
			dest[i] = fn( src[i] )
		next
		return n
	endfunction

	function transform( of F )( src, dest mutable, fn as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __AlgoTransforms( F, std.refl.typeof( src[0] ) )
		return std.algorithm.transform( src, dest.mutable_view( ), fn )
	endfunction

	function copy( of T )( src, dest as MutableView( of T ) ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and std.refl.valid( dest[0] = src[0] )
		Pre( dest.size( ) >= src.size( ), "copy destination size {} is smaller than source size {}", dest.size( ), src.size( ) )
		var n = src.size( )
		for i = 0 to n
			dest[i] = src[i]
		next
		return n
	endfunction

	function copy( src, dest mutable ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.valid( dest[0] = src[0] )
		return std.algorithm.copy( src, dest.mutable_view( ) )
	endfunction

	function copy_if( of T, F )( src, dest as MutableView( of T ), pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __tests( F, std.refl.typeof( src[0] ) ) and std.refl.valid( dest[0] = src[0] )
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

	function copy_if( of F )( src, dest mutable, pred as F ) as Int64 where __AlgoIsReadable( std.refl.typeof( src ) ) and __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( src[0] ) ) and std.refl.valid( dest[0] = src[0] )
		return std.algorithm.copy_if( src, dest.mutable_view( ), pred )
	endfunction

	function swap_ranges( of A, B )( a as MutableView( of A ), b as MutableView( of B ) ) where std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		Pre( a.size( ) = b.size( ), "swap_ranges sizes {} and {} do not match", a.size( ), b.size( ) )
		for i = 0 to a.size( )
			std.swap( a[i], b[i] )
		next
	endfunction

	function swap_ranges( of A )( a as MutableView( of A ), b mutable ) where __AlgoIsWritableContainer( std.refl.typeof( b ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a, b.mutable_view( ) )
	endfunction

	function swap_ranges( of B )( a mutable, b as MutableView( of B ) ) where __AlgoIsWritableContainer( std.refl.typeof( a ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a.mutable_view( ), b )
	endfunction

	function swap_ranges( a mutable, b mutable ) where __AlgoIsWritableContainer( std.refl.typeof( a ) ) and __AlgoIsWritableContainer( std.refl.typeof( b ) ) and std.refl.typeof( a[0] ) is std.refl.typeof( b[0] )
		std.algorithm.swap_ranges( a.mutable_view( ), b.mutable_view( ) )
	endfunction

	function replace( of T )( dest as MutableView( of T ), old_val, new_val ) where std.refl.valid( dest[0] = old_val ) and std.refl.valid( dest[0] = new_val )
		for i = 0 to dest.size( )
			if dest[i] = old_val then
				dest[i] = new_val
			endif
		next
	endfunction

	function replace( dest mutable, old_val, new_val ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.valid( dest[0] = old_val ) and std.refl.valid( dest[0] = new_val )
		std.algorithm.replace( dest.mutable_view( ), old_val, new_val )
	endfunction

	function replace_if( of T, F )( dest as MutableView( of T ), pred as F, new_val ) where __tests( F, std.refl.typeof( dest[0] ) ) and std.refl.valid( dest[0] = new_val )
		for i = 0 to dest.size( )
			if pred( dest[i] ) then
				dest[i] = new_val
			endif
		next
	endfunction

	function replace_if( of F )( dest mutable, pred as F, new_val ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) ) and std.refl.valid( dest[0] = new_val )
		std.algorithm.replace_if( dest.mutable_view( ), pred, new_val )
	endfunction

	function reverse( of T )( dest as MutableView( of T ) )
		__AlgoReverseRange( dest, 0, dest.size( ) )
	endfunction

	function reverse( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) )
		std.algorithm.reverse( dest.mutable_view( ) )
	endfunction

	function rotate_left( of T )( dest as MutableView( of T ), n as Int64 )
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

	function rotate_right( of T )( dest as MutableView( of T ), n as Int64 )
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

	function partition( of F )( dest mutable, pred as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.partition( dest.mutable_view( ), pred )
	endfunction

	function remove( of T )( dest as MutableView( of T ), value ) as Int64 where std.refl.valid( dest[0] = value )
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

	function remove( dest mutable, value ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and std.refl.valid( dest[0] = value )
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

	function remove_if( of F )( dest mutable, pred as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __tests( F, std.refl.typeof( dest[0] ) )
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

	function unique( of F )( dest mutable, eq as F ) as Int64 where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		return std.algorithm.unique( dest.mutable_view( ), eq )
	endfunction

	' ------------------------------------------------------------------------
	' Sorting
	' ------------------------------------------------------------------------

	function unstable_sort( of T, F )( dest as MutableView( of T ), before as F ) where __orders( F, std.refl.typeof( dest[0] ) )
		var limit = 0 as Int64
		var n = dest.size( )
		while n > 0
			n = n / 2
			limit = limit + 2
		wend
		__AlgoQuickSort( dest, 0, dest.size( ), limit, before )
	endfunction

	function unstable_sort( of T )( dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.unstable_sort( dest, function( a, b ) __sorts_before( a, b ) )
	endfunction

	function unstable_sort( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.unstable_sort( dest.mutable_view( ) )
	endfunction

	function unstable_sort( of F )( dest mutable, before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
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

	function sort( of T )( dest as MutableView( of T ) ) where __has_less( std.refl.typeof( dest[0] ) )
		if __is_integer( std.refl.typeof( dest[0] ) ) then
			std.algorithm.unstable_sort( dest )
		else
			std.algorithm.sort( dest, function( a, b ) __sorts_before( a, b ) )
		endif
	endfunction

	function sort( dest mutable ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __has_less( std.refl.typeof( dest[0] ) )
		std.algorithm.sort( dest.mutable_view( ) )
	endfunction

	function sort( of F )( dest mutable, before as F ) where __AlgoIsWritableContainer( std.refl.typeof( dest ) ) and __orders( F, std.refl.typeof( dest[0] ) )
		std.algorithm.sort( dest.mutable_view( ), before )
	endfunction
endnamespace

operator =( lhs as std.algorithm.IndexPair, rhs as std.algorithm.IndexPair ) precedence 10 as Boolean
	return lhs.first = rhs.first and lhs.second = rhs.second
endoperator

operator <>( lhs as std.algorithm.IndexPair, rhs as std.algorithm.IndexPair ) precedence 10 as Boolean
	return not ( lhs = rhs )
endoperator
