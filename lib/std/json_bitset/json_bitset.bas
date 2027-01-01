' PROVIDES: std.json.bit_string, std.json.bit_array, std.json.bit_number
' PROVIDES: std.json.maps.BitString, std.json.maps.BitArray, std.json.maps.BitNumber, std.json.maps.NoBitLayout
' std.Bitset and std.DynamicBitset.  They have no layout unless one is asked
' for, on a member or a customize block
import std.bitset
import std.json

namespace std.json
	function __is_bitset( T as Type const ) as Boolean
		return std.refl.is_instantiation_of( T, std.Bitset ) or T is std.DynamicBitset
	endfunction
endnamespace

namespace std.json.maps
	' A string of 0 and 1, as the bit set writes itself: a std.Bitset has its
	' highest bit first, as a binary number, and a std.DynamicBitset has bit 0
	' first
	class BitString
		function kind( ) as std.json.Kind
			return std.json.Kind.string
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__is_bitset( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.write_string( value as String )
		endfunction

		unsafe function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var start = reader.position( )
			var result as T
			var bad_unit = false
			var bad_size = false
			reader.read_text( function( units )
				foreach unit in units
					if ( unit as UInt8 ) <> 48u8 and ( unit as UInt8 ) <> 49u8 then
						bad_unit = true
						return
					endif
				next
				' A std.DynamicBitset has bit 0 first, as its text does, and a
				' std.Bitset has it last
				when T is std.DynamicBitset then
					result = std.DynamicBitset( units.size( ) )
					for n = 0 to units.size( )
						result[n] = ( units[n] as UInt8 ) = 49u8
					next
				else
					if units.size( ) <> result.size( ) then
						bad_size = true
						return
					endif
					for n = 0 to units.size( )
						result[units.size( ) - 1 - n] = ( units[n] as UInt8 ) = 49u8
					next
				endwhen
			endfunction )
			if bad_unit then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.invalid_bits, "Expected a string of 0s and 1s" )
			endif
			if bad_size then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.wrong_size, "The bits are the wrong number for " + std.refl.typename( T ) )
			endif
			return result
		endfunction
	endclass

	' An array of Booleans, bit 0 first
	class BitArray
		function kind( ) as std.json.Kind
			return std.json.Kind.array
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__is_bitset( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.open( "[" )
			for n = 0 to value.size( )
				out.separate( n = 0 )
				out.write_boolean( value[n] )
			next
			out.close( "]" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var result as T
			var count = 0
			reader.begin_array( )
			while reader.has_element( )
				when T is std.DynamicBitset then
					result.append( reader.read_boolean( ) )
				else
					if count = result.size( ) then
						throw reader.error( std.json.ParseReason.wrong_size, "There are too many bits for " + std.refl.typename( T ) )
					endif
					result[count] = reader.read_boolean( )
				endwhen
				count = count + 1
			wend
			if count <> result.size( ) then
				throw reader.error( std.json.ParseReason.wrong_size, "There are too few bits for " + std.refl.typename( T ) )
			endif
			return result
		endfunction
	endclass

	' A std.Bitset as the number that its bits are.  A std.DynamicBitset has no
	' such number, as that would lose how many bits there are
	class BitNumber
		function kind( ) as std.json.Kind
			return std.json.Kind.number
		endfunction

		function takes( T as Type const ) as Boolean
			return std.refl.is_instantiation_of( T, std.Bitset )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.write_number( value.bits( ) )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			alias Word = std.refl.typeof( std.refl.value( T ).bits( ) )
			return T( reader.read_number( Word ) )
		endfunction
	endclass

	' What a bit set is until a layout is asked for
	class NoBitLayout
		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias T = std.refl.typeof( value )
			const no_layout = std.json.__refuse( "std.json has no layout for " + std.refl.typename( T ) + ": ask for std.json.bit_string, bit_array or bit_number on the member or a customize block" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			const no_layout = std.json.__refuse( "std.json has no layout for " + std.refl.typename( T ) + ": ask for std.json.bit_string, bit_array or bit_number on the member or a customize block" )
		endfunction
	endclass
endnamespace

namespace std.json
	const bit_string = std.json.maps.BitString( )
	const bit_array = std.json.maps.BitArray( )
	const bit_number = std.json.maps.BitNumber( )
	const __no_bit_layout = std.json.maps.NoBitLayout( )
endnamespace

@std.json.__no_bit_layout
customize( of T ) std.json.Mapping( of std.Bitset( of T ) )
	alias Values = std.json.__NoValues
endcustomize

@std.json.__no_bit_layout
customize std.json.Mapping( of std.DynamicBitset )
	alias Values = std.json.__NoValues
endcustomize
