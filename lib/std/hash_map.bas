' PROVIDES: std.HashMap std.HashSet std.Entry
' import std.hash_map: std.HashMap and std.HashSet

' Whether an array can make Ts by itself
function __HasDefault( T as Type const ) as Boolean
	return std.refl.is_valid( T[1] )
endfunction

' Room for a key and its value.  Whether it is used is in the map's tags
class __Slot( of K, V )
	var key as K
	var value as V
endclass

' The same, of types that need to be given something to make one
class __MaybeSlot( of K, V )
	var key as __Maybe( of K )
	var value as __Maybe( of V )
endclass

function __NewSlot( K as Type const, V as Type const ) as __Slot( of K, V ) where __HasDefault( K ) and __HasDefault( V )
	var slot as __Slot( of K, V )
	return slot
endfunction

function __NewSlot( K as Type const, V as Type const ) as __MaybeSlot( of K, V ) where not ( __HasDefault( K ) and __HasDefault( V ) )
	var slot as __MaybeSlot( of K, V )
	return slot
endfunction

' The value of a HashSet's map
class __Nothing
endclass

namespace std
	' A key of a HashMap and its value
	class Entry( of K, V )
		var key as K
		var value as V

		function Entry( readonly key as K, readonly value as V )
			self.key = key
			self.value = value
		endfunction
	endclass

	' Values that are found by their keys, in no order.
	'
	' This is the design of Boost's unordered_flat_map.  The slots are in groups of
	' 15, and each group has 16 tags: one for each slot, 0 when it is free and
	' otherwise 8 bits of its key's hash, which are compared all at once, and a last
	' one that says which hashes did not fit in the group.  A key is in the first
	' group with room of those its hash gives, so looking for one ends at a group
	' that nothing like it was too much for.  Taking a key out leaves nothing behind
	class HashMap( of K, V ) where std.is_hashable( K ) and __has_equals( K )
		alias Key = K
		alias Value = V
		private var tags as UInt8[]
		private var slots as std.refl.typeof( __NewSlot( K, V ) )[]
		private var count = 0
		' How many keys can be added before the slots are made again
		private var room = 0
		' The number of groups is a power of 2, so that some bits of a hash are its
		' first group
		private var last_group = -1

		function size( ) as Int64
			return count
		endfunction

		function is_empty( ) as Boolean
			return count = 0
		endfunction

		function contains( readonly key as K ) as Boolean
			return __find( key, std.hash( key ) ) >= 0
		endfunction

		' The units of a String, which are not copied to look for it
		function contains( readonly units ) as Boolean where K is String and __IsUnits( std.refl.typeof( units ) )
			return __find_units( units ) >= 0
		endfunction

		' A copy of the key's value, or nothing
		function find( readonly key as K ) as Optional( of V ) where std.refl.is_copyable( V )
			return __optional( __find( key, std.hash( key ) ) )
		endfunction

		function find( readonly units ) as Optional( of V ) where K is String and std.refl.is_copyable( V ) and __IsUnits( std.refl.typeof( units ) )
			return __optional( __find_units( units ) )
		endfunction

		function value_or( readonly key as K, readonly fallback as V ) as V where std.refl.is_copyable( V )
			var at = __find( key, std.hash( key ) )
			if at < 0 then
				return fallback
			endif
			return __value( at )
		endfunction

		function value_or( readonly units, readonly fallback as V ) as V where K is String and std.refl.is_copyable( V ) and __IsUnits( std.refl.typeof( units ) )
			var at = __find_units( units )
			if at < 0 then
				return fallback
			endif
			return __value( at )
		endfunction

		' A copy of the key's value.  With no such key, a precondition violation
		operator []( readonly key as K ) as V
			var at = __find( key, std.hash( key ) )
			if at < 0 then
				precondition_violation( "no such key" )
			endif
			return __value( at )
		endoperator

		' Adds the key, or replaces its value
		operator []=( readonly key as K, readonly value as V )
			var hashed = std.hash( key )
			var at = __find( key, hashed )
			if at < 0 then
				__fill( __add( hashed ), key, value )
			else
				__set_value( at, value )
			endif
		endoperator

		' Adds the key, unless it is there already.  Gives whether it was added
		function insert( readonly key as K, readonly value as V ) as Boolean
			var hashed = std.hash( key )
			if __find( key, hashed ) >= 0 then
				return false
			endif
			__fill( __add( hashed ), key, value )
			return true
		endfunction

		' Calls work with the key's value, which it can change where it is.  Gives
		' whether there is such a key
		function update( readonly key as K, readonly work ) as Boolean
			var at = __find( key, std.hash( key ) )
			if at < 0 then
				return false
			endif
			__use( at, work )
			return true
		endfunction

		' The same, after adding the key with the value initial when it is not there
		function update_or_insert( readonly key as K, readonly initial as V, readonly work )
			var hashed = std.hash( key )
			var at = __find( key, hashed )
			if at < 0 then
				at = __add( hashed )
				__fill( at, key, initial )
			endif
			__use( at, work )
		endfunction

		' Only a key that is not there yet is made into a String
		function update_or_insert( readonly units, readonly initial as V, readonly work ) where K is String and __IsUnits( std.refl.typeof( units ) )
			var at = __find_units( units )
			if at < 0 then
				var key = __units_text( units )
				at = __add( std.hash( key ) )
				__fill( at, key, initial )
			endif
			__use( at, work )
		endfunction

		' Gives whether there was such a key
		function remove( readonly key as K ) as Boolean
			var at = __find( key, std.hash( key ) )
			if at < 0 then
				return false
			endif
			__free( at )
			return true
		endfunction

		' Removes every entry where pred( key, value ) is true, returning how many
		' were removed
		function erase_if( of F )( pred as F ) as Int64 where std.refl.is_valid( not std.refl.value( F )( std.refl.value( K ), std.refl.value( V ) ) )
			var removed = 0 as Int64
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					var drop = false
					if __HasDefault( K ) and __HasDefault( V ) then
						drop = pred( slots[at].key, slots[at].value )
					else
						drop = pred( slots[at].key.value, slots[at].value.value )
					endif
					if drop then
						__free( at )
						removed = removed + 1
					endif
				endif
			next
			return removed
		endfunction

		' Removes the key and gives its value, which is moved.  With no such key, a
		' precondition violation
		function take( readonly key as K ) as V
			var at = __find( key, std.hash( key ) )
			if at < 0 then
				precondition_violation( "no such key" )
			endif
			var slot = __NewSlot( K, V )
			swap( slots[at], slot )
			__free( at )
			if __HasDefault( K ) and __HasDefault( V ) then
				var value as V
				swap( slot.value, value )
				return value
			else
				return __TakeValue( slot.value )
			endif
		endfunction

		function clear( )
			tags = UInt8[0]
			slots.clear( )
			count = 0
			room = 0
			last_group = -1
		endfunction

		' Makes room for this many keys in all, so that adding them moves nothing
		function reserve( keys as Int64 )
			if keys - count > room then
				__rebuild( __groups_for( keys ) )
			endif
		endfunction

		' Calls work with each key and its value, without copying them
		function each( work )
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					if __HasDefault( K ) and __HasDefault( V ) then
						work( slots[at].key, slots[at].value )
					else
						work( slots[at].key.value, slots[at].value.value )
					endif
				endif
			next
		endfunction

		function keys( ) as K[] where std.refl.is_copyable( K )
			var result as K[]
			result.reserve( count )
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					result.append( __key( at ) )
				endif
			next
			return result
		endfunction

		function values( ) as V[] where std.refl.is_copyable( V )
			var result as V[]
			result.reserve( count )
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					result.append( __value( at ) )
				endif
			next
			return result
		endfunction

		operator as String
			var text = "{"
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					if text.size( ) > 1 then
						text.append( ", " )
					endif
					if __HasDefault( K ) and __HasDefault( V ) then
						text.append( std.__Text( slots[at].key ) + ": " + std.__Text( slots[at].value ) )
					else
						text.append( std.__Text( slots[at].key.value ) + ": " + std.__Text( slots[at].value.value ) )
					endif
				endif
			next
			text.append( "}" )
			return text
		endoperator

		' FOREACH goes through these positions, and skips those that have nothing
		function __foreach_size( ) as Int64
			return slots.size( )
		endfunction

		function __foreach_has( at as Int64 ) as Boolean
			return tags[( at / 15 ) * 16 + at % 15] <> ( 0 as UInt8 )
		endfunction

		function __foreach_at( at as Int64 )
			return std.Entry( of K, V )( __key( at ), __value( at ) )
		endfunction

		function __Same( other as std.HashMap( of K, V ) ) as Boolean
			if count <> other.count then
				return false
			endif
			for at = 0 to slots.size( )
				if __foreach_has( at ) then
					if __HasDefault( K ) and __HasDefault( V ) then
						var there = other.__find( slots[at].key, std.hash( slots[at].key ) )
						if there < 0 or not ( slots[at].value = other.slots[there].value ) then
							return false
						endif
					else
						var there = other.__find( slots[at].key.value, std.hash( slots[at].key.value ) )
						if there < 0 or not ( slots[at].value.value = other.slots[there].value.value ) then
							return false
						endif
					endif
				endif
			next
			return true
		endfunction

		function __key( at as Int64 ) as K
			if __HasDefault( K ) and __HasDefault( V ) then
				return slots[at].key
			else
				return slots[at].key.value
			endif
		endfunction

		private function __value( at as Int64 ) as V
			if __HasDefault( K ) and __HasDefault( V ) then
				return slots[at].value
			else
				return slots[at].value.value
			endif
		endfunction

		private function __set_value( at as Int64, readonly value as V )
			if __HasDefault( K ) and __HasDefault( V ) then
				slots[at].value = value
			else
				slots[at].value.value = value
			endif
		endfunction

		private function __fill( at as Int64, readonly key as K, readonly value as V )
			if __HasDefault( K ) and __HasDefault( V ) then
				slots[at].key = key
				slots[at].value = value
			else
				slots[at].key.value = key
				slots[at].value.value = value
			endif
		endfunction

		private function __use( at as Int64, work )
			if __HasDefault( K ) and __HasDefault( V ) then
				work( slots[at].value )
			else
				work( slots[at].value.value )
			endif
		endfunction

		private function __optional( at as Int64 ) as Optional( of V )
			if at < 0 then
				return Optional( of V )( )
			endif
			return Optional( of V )( __value( at ) )
		endfunction

		' A tag, which is not 0, from the lowest bits of a hash
		private function __tag( hashed as UInt64 ) as UInt8
			var bits = hashed & ( 255 as UInt64 )
			if bits = ( 0 as UInt64 ) then
				return 8 as UInt8
			endif
			return bits as UInt8
		endfunction

		' The bit of a group's last tag for a hash that did not fit in it
		private function __overflow( hashed as UInt64 ) as UInt8
			return ( 1 as UInt8 ) << ( ( hashed & ( 7 as UInt64 ) ) as Int64 )
		endfunction

		private function __first_group( hashed as UInt64 ) as Int64
			return ( hashed >> 32 ) as Int64 & last_group
		endfunction

		' The slot a key is in, or -1
		function __find( readonly key, hashed as UInt64 ) as Int64
			if count = 0 then
				return -1
			endif
			var group = __first_group( hashed )
			var tag = __tag( hashed )
			var tried = 0
			loop
				var all = std.simd.UInt8x16( tags, group * 16 )
				var hits = std.simd.bits( all = tag ) & ( 32767 as UInt64 )
				while hits <> ( 0 as UInt64 )
					var at = group * 15 + std.math.count_trailing_zeros( hits )
					if __is_key( at, key ) then
						return at
					endif
					hits = hits & ( hits - ( 1 as UInt64 ) )
				wend
				if ( all[15] & __overflow( hashed ) ) = ( 0 as UInt8 ) then
					return -1
				endif
				tried = tried + 1
				if tried > last_group then
					return -1
				endif
				group = ( group + tried ) & last_group
			endloop
		endfunction

		private unsafe function __is_key( at as Int64, readonly key ) as Boolean
			if __IsUnits( std.refl.typeof( key ) ) and K is String then
				if __HasDefault( V ) then
					return slots[at].key.__IsText( std.sys.handle_of( key ), key.size( ) )
				else
					return slots[at].key.value.__IsText( std.sys.handle_of( key ), key.size( ) )
				endif
			elseif __HasDefault( K ) and __HasDefault( V ) then
				return slots[at].key = key
			else
				return slots[at].key.value = key
			endif
		endfunction

		private unsafe function __find_units( readonly units ) as Int64
			if __CheckUnits( std.sys.view( Char8, std.sys.handle_of( units ), units.size( ) ) ) then
				return __find( units, std.hash( units ) )
			endif
			' Text can be written in several ways, which a String sorts out
			var key = __units_text( units )
			return __find( key, std.hash( key ) )
		endfunction

		private unsafe function __units_text( readonly units ) as String
			return String( std.sys.view( Char8, std.sys.handle_of( units ), units.size( ) ) )
		endfunction

		' Takes a free slot for a key that is not there
		private function __add( hashed as UInt64 ) as Int64
			if room = 0 then
				' Taking keys out can use up the room too.  Then as many groups will do
				__rebuild( __groups_for( count + count / 8 + 1 ) )
			endif
			room = room - 1
			count = count + 1
			return __take_free( hashed )
		endfunction

		' There is always a free slot
		private function __take_free( hashed as UInt64 ) as Int64
			var group = __first_group( hashed )
			var tried = 0
			loop
				var free = std.simd.bits( std.simd.UInt8x16( tags, group * 16 ) = ( 0 as UInt8 ) ) & ( 32767 as UInt64 )
				if free <> ( 0 as UInt64 ) then
					var n = std.math.count_trailing_zeros( free )
					tags[group * 16 + n] = __tag( hashed )
					return group * 15 + n
				endif
				tags[group * 16 + 15] = tags[group * 16 + 15] | __overflow( hashed )
				tried = tried + 1
				group = ( group + tried ) & last_group
			endloop
		endfunction

		private function __free( at as Int64 )
			slots[at] = __NewSlot( K, V )
			var group = at / 15
			tags[group * 16 + at % 15] = 0 as UInt8
			count = count - 1
			' Looking for a key goes on past a group that was once full, so using such
			' slots again and again would make that slower.  They only count as room
			' once the slots are made again
			if tags[group * 16 + 15] = ( 0 as UInt8 ) then
				room = room + 1
			endif
		endfunction

		' How many groups have room for this many keys, with 1/8 of the slots free
		private function __groups_for( keys as Int64 ) as Int64
			var groups = 1
			while ( groups * 15 * 7 ) / 8 < keys
				groups = groups * 2
			wend
			return groups
		endfunction

		private cold function __rebuild( groups as Int64 )
			var old_tags = UInt8[groups * 16]
			alias Slot = std.refl.typeof( __NewSlot( K, V ) )
			var old_slots = Slot[groups * 15]
			swap( tags, old_tags )
			swap( slots, old_slots )
			last_group = groups - 1
			room = ( groups * 15 * 7 ) / 8 - count
			for from = 0 to const old_slots.size( )
				if old_tags[( from / 15 ) * 16 + from % 15] <> ( 0 as UInt8 ) then
					if __HasDefault( K ) and __HasDefault( V ) then
						var slot = __take_free( std.hash( old_slots[from].key ) )
						swap( slots[slot], old_slots[from] )
					else
						var slot = __take_free( std.hash( old_slots[from].key.value ) )
						swap( slots[slot], old_slots[from] )
					endif
				endif
			next
		endfunction
	endclass

	' Different values, in no order.  See HashMap
	class HashSet( of T ) where std.is_hashable( T ) and __has_equals( T )
		alias Key = T
		alias Value = T
		private var map as std.HashMap( of T, __Nothing )

		function size( ) as Int64
			return map.size( )
		endfunction

		function is_empty( ) as Boolean
			return map.is_empty( )
		endfunction

		function contains( readonly value as T ) as Boolean
			return map.contains( value )
		endfunction

		' The units of a String, which are not copied to look for it
		function contains( readonly units ) as Boolean where T is String and __IsUnits( std.refl.typeof( units ) )
			return map.contains( units )
		endfunction

		' Gives whether it was added, and not there already
		function insert( readonly value as T ) as Boolean
			return map.insert( value, __Nothing( ) )
		endfunction

		' Gives whether it was there
		function remove( readonly value as T ) as Boolean
			return map.remove( value )
		endfunction

		' Removes every value where pred( value ) is true, returning how many were
		' removed
		function erase_if( of F )( pred as F ) as Int64 where __tests( F, T )
			return map.erase_if( function( value, _ ) pred( value ) )
		endfunction

		function clear( )
			map.clear( )
		endfunction

		' Makes room for this many values in all
		function reserve( values as Int64 )
			map.reserve( values )
		endfunction

		' Calls work with each value, without copying it
		function each( work )
			map.each( function( value, nothing ) work( value ) )
		endfunction

		function values( ) as T[] where std.refl.is_copyable( T )
			return map.keys( )
		endfunction

		operator as String
			var text = "{"
			map.each( function( value, nothing )
				if text.size( ) > 1 then
					text.append( ", " )
				endif
				text.append( std.__Text( value ) )
			endfunction )
			text.append( "}" )
			return text
		endoperator

		function __foreach_size( ) as Int64
			return map.__foreach_size( )
		endfunction

		function __foreach_has( at as Int64 ) as Boolean
			return map.__foreach_has( at )
		endfunction

		function __foreach_at( at as Int64 ) as T
			return map.__key( at )
		endfunction

		function __Same( readonly other as std.HashSet( of T ) ) as Boolean
			if size( ) <> other.size( ) then
				return false
			endif
			var same = true
			map.each( function( value, nothing ) same = same and other.contains( value ) )
			return same
		endfunction
	endclass
endnamespace

' Two are equal when they have the same keys, with equal values
operator =( of K, V )( lhs as std.HashMap( of K, V ), readonly rhs as std.HashMap( of K, V ) ) precedence 10 as Boolean where __has_equals( V )
	return lhs.__Same( rhs )
endoperator

operator <>( of K, V )( lhs as std.HashMap( of K, V ), readonly rhs as std.HashMap( of K, V ) ) precedence 10 as Boolean where __has_equals( V )
	return not lhs.__Same( rhs )
endoperator

operator =( of T )( lhs as std.HashSet( of T ), readonly rhs as std.HashSet( of T ) ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( of T )( lhs as std.HashSet( of T ), readonly rhs as std.HashSet( of T ) ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator
