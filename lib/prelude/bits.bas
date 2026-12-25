' ----------------------------------------------------------------------------
' Bits
' ----------------------------------------------------------------------------

declare function __ByteSwap intrinsic "llvm.bswap" ( value as UInt64 ) as UInt64
declare function __TrailingZeros intrinsic "llvm.cttz" ( value as UInt64, zero_is_poison as Boolean ) as UInt64
declare function __PopCount intrinsic "llvm.ctpop" ( value as UInt64 ) as UInt64

' The methods of arrays that are written here: a.find( x ) is a call of
' __array_find( a, x ), and so on.  values is untyped so that it can be a fixed
' array too
function __has_equals( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
endfunction

function __has_less( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction

' Whether test is a function that takes a T and gives a Boolean
function __tests( F as Type const, T as Type const ) as Boolean
	return std.refl.valid( not std.refl.value( F )( std.refl.value( T ) ) )
endfunction

' Whether before is a function that takes two Ts and gives a Boolean
function __orders( F as Type const, T as Type const ) as Boolean
	return std.refl.valid( not std.refl.value( F )( std.refl.value( T ), std.refl.value( T ) ) )
endfunction

' Whether a T is only its bytes, so that copying one is fast
function __is_plain( T as Type const ) as Boolean
	return not std.refl.isclass( T ) and not std.refl.valid( std.refl.rank( T ) )
endfunction

function __is_float( T as Type const ) as Boolean
	return T is Float32 or T is Float64
endfunction

function __is_integer( T as Type const ) as Boolean
	return __is_plain( T ) and std.refl.valid( std.refl.value( T ) & std.refl.value( T ) )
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

unsafe function __array_find( values, value, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.typeof( value ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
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

unsafe function __array_find_text( values, text as String, start as Int64 = 0 ) as Optional( of Int64 )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	return __Found( __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), start ) )
endfunction

unsafe function __array_contains_text( values, text as String ) as Boolean
	return __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), 0 ) >= 0
endfunction

unsafe function __array_find_any( values, wanted, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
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

unsafe function __array_find_any_text( values, wanted as String, start as Int64 = 0 ) as Optional( of Int64 )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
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

unsafe function __array_matches_at( values, index as Int64, other ) as Boolean where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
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

unsafe function __array_matches_at_text( values, index as Int64, text as String ) as Boolean
	Pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
	var count = text.__UnitCount( )
	return count <= values.size( ) - index and __SameUnits( std.sys.offset( std.sys.handle_of( values ), index ), text.__FirstUnit( ), count )
endfunction

function __array_find_if( of F )( values, test as F, start as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	for i = start to const values.size( )
		if test( values[i] ) then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __array_contains( values, value ) as Boolean where __can_find( std.refl.typeof( value ) )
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

function __array_contains_if( of F )( values, test as F ) as Boolean where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	foreach element in values
		if test( element ) then
			return true
		endif
	next
	return false
endfunction

' The order of sort( ): <, with every NaN after the numbers
function __sorts_before( of T )( a as T, b as T ) as Boolean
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
function __merge_sorted( of T, F )( items as T[], before as F, are_values as Boolean const ) as T[]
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
		swap( from, into )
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
		items = __merge_sorted( items, before, TRUE )
		for i = 0 to size
			values[i] = items[i]
		next
	else
		' Where each element comes from is sorted, as they may not be copyable
		var order = Int64[size]
		for i = 0 to size
			order[i] = i
		next
		order = __merge_sorted( order, function( a as Int64, b as Int64 ) before( values[a], values[b] ), FALSE )
		for start = 0 to size
			' Follows the elements that take each other's places
			var at = start
			while order[at] <> start
				var from = order[at]
				swap( values[at], values[from] )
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
function __array_unstable_sort_by( of F )( values mutable, before as F ) where __orders( F, std.refl.elementtype( std.refl.typeof( values ) ) )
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
			swap( low, middle )
		endif
		if before( values[high], values[middle] ) then
			middle = high
			if before( values[middle], values[low] ) then
				middle = low
			endif
		endif
		swap( values[begin], values[middle] )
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
			swap( values[i], values[j] )
			i = i + 1
			j = j - 1
		endloop
		if j > begin then
			swap( values[begin], values[j] )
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
			swap( values[at], values[at - 1] )
			at = at - 1
		wend
	next
endfunction

function __heap_sort( of F )( values mutable, first as Int64, last as Int64, before as F )
	var size = last - first
	for root = size / 2 - 1 to -1 step -1
		__sift_down( values, first, root, size, before )
	next
	for count = size - 1 to 0 step -1
		swap( values[first], values[first + count] )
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
		swap( values[first + root], values[first + child] )
		root = child
	wend
endfunction

namespace std
	' An Optional that has the value
	function some( of T )( value as T ) as Optional( of T )
		Post( Result.has_value( ) )
		return Optional( of T )( value )
	endfunction

	' The same, on the heap
	function box( of T )( value as T ) as std.Box( of T )
		return std.Box( of T )( value )
	endfunction
endnamespace
