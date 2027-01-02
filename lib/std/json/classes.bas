' PROVIDES: std.json.Mapping, std.json.to_json, std.json.write, std.json.auto
' PROVIDES: std.json.from_json
' PROVIDES: std.json.name, std.json.use, std.json.ignored, std.json.write_null
' PROVIDES: std.json.reflect, std.json.reflect_all, std.json.default_value
' PROVIDES: std.json.enum_string, std.json.enum_string_or_number, std.json.as_value, std.json.map
' PROVIDES: std.json.entries, std.json.pairs, std.json.set
' PROVIDES: std.json.quoted, std.json.number_or_quoted, std.json.maps.Number
' PROVIDES: std.json.allow_nan, std.json.allow_infinity, std.json.allow_non_finite
' PROVIDES: std.json.scientific, std.json.decimal, std.json.significant_digits
' PROVIDES: std.json.negative_zero_as_zero, std.json.negative_zero_as_real
' PROVIDES: std.json.strict
' Writing and reading values with the mapping worked out from their types
import std.char8_view
import std.hash_map
import std.nullable
import std.tuple

namespace std.json
	' Whether a number is written as it is, or in quotes, as a string.  maybe
	' writes it as it is and reads either
	enum __Quoted
		never
		always
		maybe
	endenum

	enum __FloatFormat
		shortest
		scientific
		decimal
	endenum

	enum __NegativeZero
		minus_zero
		zero
		minus_zero_point_zero
	endenum

	' The options of a number.  Each is an annotation of its own, and those of a
	' member are gathered into one std.json.maps.Number
	class __Quoting
		var mode as std.json.__Quoted

		function __Quoting( )
		endfunction

		function __Quoting( mode as std.json.__Quoted )
			self.mode = mode
		endfunction
	endclass

	class __AllowNonFinite
		var takes_nan as Boolean
		var takes_infinity as Boolean

		function __AllowNonFinite( )
		endfunction

		function __AllowNonFinite( takes_nan as Boolean, takes_infinity as Boolean )
			self.takes_nan = takes_nan
			self.takes_infinity = takes_infinity
		endfunction
	endclass

	class __Format
		var format as std.json.__FloatFormat
		var digits = -1

		function __Format( )
		endfunction

		function __Format( format as std.json.__FloatFormat, digits as Int64 = -1 )
			self.format = format
			self.digits = digits
		endfunction

		' With a number of digits
		operator ()( digits as Int64 ) as std.json.__Format
			pre( digits >= 0 and digits <= 1000, "the digits of a number are from 0 to 1000" )
			return std.json.__Format( format, digits )
		endoperator
	endclass

	class __Zero
		var negative_zero as std.json.__NegativeZero

		function __Zero( )
		endfunction

		function __Zero( negative_zero as std.json.__NegativeZero )
			self.negative_zero = negative_zero
		endfunction
	endclass

	function __is_number_option( A as Type const ) as Boolean
		return A is std.json.__Quoting or A is std.json.__AllowNonFinite or A is std.json.__Format or A is std.json.__Zero
	endfunction

	' Whether any member of T has a number option.  It is asked first, as for
	' value mappings
	function __any_member_option( T as Type const ) as Boolean
		foreach m in std.refl.all_members( T )
			foreach a in std.refl.annotations( m )
				alias A = std.refl.typeof( a )
				when std.json.__is_number_option( A ) then
					return true
				endwhen
			next
		next
		return false
	endfunction

	function __any_item_option( M as Type const ) as Boolean
		foreach item in std.refl.block_items( M )
			foreach a in std.refl.annotations( item )
				alias A = std.refl.typeof( a )
				when std.json.__is_number_option( A ) then
					return true
				endwhen
			next
		next
		return false
	endfunction

	function __member_has_option( T as Type const, name as String ) as Boolean
		foreach m in std.refl.all_members( T )
			if m.name = name then
				foreach a in std.refl.annotations( m )
					alias A = std.refl.typeof( a )
					when std.json.__is_number_option( A ) then
						return true
					endwhen
				next
			endif
		next
		return false
	endfunction

	function __item_has_option( M as Type const, name as String ) as Boolean
		foreach item in std.refl.block_items( M )
			if item.name = name then
				foreach a in std.refl.annotations( item )
					alias A = std.refl.typeof( a )
					when std.json.__is_number_option( A ) then
						return true
					endwhen
				next
			endif
		next
		return false
	endfunction

	function __add_option( number as std.json.maps.Number mutable, option )
		alias O = std.refl.typeof( option )
		when O is std.json.__Quoting then
			number.quoted = option.mode
		elsewhen O is std.json.__AllowNonFinite then
			number.allow_nan = number.allow_nan or option.takes_nan
			number.allow_infinity = number.allow_infinity or option.takes_infinity
		elsewhen O is std.json.__Format then
			number.format = option.format
			number.digits = option.digits
		elsewhen O is std.json.__Zero then
			number.negative_zero = option.negative_zero
		endwhen
	endfunction

	' The number mapping that the options of a member make
	function __member_options( T as Type const, name as String ) as std.json.maps.Number
		var result as std.json.maps.Number
		foreach m in std.refl.all_members( T )
			if m.name = name then
				foreach a in std.refl.annotations( m )
					alias A = std.refl.typeof( a )
					when std.json.__is_number_option( A ) then
						std.json.__add_option( result, a )
					endwhen
				next
			endif
		next
		return result
	endfunction

	function __item_options( M as Type const, name as String ) as std.json.maps.Number
		var result as std.json.maps.Number
		foreach item in std.refl.block_items( M )
			if item.name = name then
				foreach a in std.refl.annotations( item )
					alias A = std.refl.typeof( a )
					when std.json.__is_number_option( A ) then
						std.json.__add_option( result, a )
					endwhen
				next
			endif
		next
		return result
	endfunction

	' A member of T whose value is a V has number options: how many say whether
	' it is quoted, the format and -0, and how many are for floats
	function __check_options( T as Type const, V as Type const, quoting as Int64, formats as Int64, zeros as Int64, for_floats as Int64 ) as Boolean
		if quoting > 1 then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has both quoted and number_or_quoted" )
		endif
		if formats > 1 then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has more than one of scientific, decimal and significant_digits" )
		endif
		if zeros > 1 then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has both negative_zero_as_zero and negative_zero_as_real" )
		endif
		if not std.json.__reaches( V, std.json.maps.Number ) then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has an option for numbers, and its " + std.refl.typename( V ) + " holds none" )
		endif
		if for_floats > 0 and not std.json.__reaches( V, std.json.maps.__Floats ) then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has an option for floats, and its " + std.refl.typename( V ) + " holds none" )
		endif
		return true
	endfunction

	' Whether an annotation of T's block, for a type with a value mapping, can
	' be given number options, as std.BigInt's can
	function __takes_number_options( T as Type const ) as Boolean
		when __is_integer( T ) or __is_float( T ) then
			return true
		elsewhen std.refl.is_customized( std.json.Mapping( of T ) ) then
			alias M = std.json.Mapping( of T )
			foreach a in std.refl.annotations( M )
				alias A = std.refl.typeof( a )
				when std.refl.has_member( A, "with_number_options" ) then
					return true
				endwhen
			next
			return false
		else
			return false
		endwhen
	endfunction

	' Whether text in quotes can be a JSON number: nothing is before or after it.
	' Reading it then checks the rest
	function __is_quoted_number( readonly bytes as View( of Byte[] ) ) as Boolean
		if bytes.size( ) = 0 then
			return false
		endif
		var first = bytes[0] as UInt8
		var last = bytes[bytes.size( ) - 1] as UInt8
		var digit_first = first >= std.json.__ascii.digit_0 and first <= std.json.__ascii.digit_9
		var digit_last = last >= std.json.__ascii.digit_0 and last <= std.json.__ascii.digit_9
		return ( digit_first or first = std.json.__ascii.minus ) and digit_last
	endfunction

	' What is in the JSON for a type, in a customize block
	customizable class Mapping( of T )
	endclass

	' The key of a member
	class name
		var value as String
	endclass

	' The member is written with the alternative mapping M for its type
	class use( of M )
		alias Alternative = M
	endclass

	class __Ignored
	endclass

	class __WriteNull
	endclass

	class __Reflect
	endclass

	class __ReflectAll
	endclass

	' What a value mapping holds when it has no values inside it
	class __NoValues
	endclass

	' No member picked a value mapping
	class __NoMapping
	endclass

	' No alternative mapping was asked for
	class __NoAlternative
	endclass

	class __AsValue
	endclass

	class __Strict
	endclass

	' How an enum is written: as its own annotations say, or as a member's do
	class __AsDeclared
	endclass

	class __EnumString
	endclass

	class __EnumStringOrNumber
	endclass

	class __Default( of V )
		var value as V
	endclass

	class __MakeDefault
		operator ()( of V )( value as V ) as std.json.__Default( of V )
			return std.json.__Default( of V )( value )
		endoperator
	endclass

	' Where there is no block
	class __NoBlock
	endclass

	' The value that reading uses for a member that the text does not have.  It
	' is how an ignored member is given to the constructor
	const default_value = std.json.__MakeDefault( )
	' Neither written nor read
	const ignored = std.json.__Ignored( )
	' An empty nullable member is written as null, not left out
	const write_null = std.json.__WriteNull( )
	' Opts in a class with private members: its public ones are written
	const reflect = std.json.__Reflect( )
	' Opts in, and private members are written too
	const reflect_all = std.json.__ReflectAll( )
	' An enum is the text of its enumerator, not its number.  An enumerator's
	' text is its name, unless std.json.name gives another
	const enum_string = std.json.__EnumString( )
	' The same when writing, and reading takes the number too
	const enum_string_or_number = std.json.__EnumStringOrNumber( )
	' On a class or a block: it is written as the one member or function that it
	' would have written, without a key or braces.  Reading makes it from that
	' value
	const as_value = std.json.__AsValue( )
	' On a class or a block: reading fails at a key that is not one of its
	' members, instead of passing over it
	const strict = std.json.__Strict( )
	' Options of a member that is a number, or an array, map or nullable value of
	' numbers, each on a line of its own, such as
	' @std.json.quoted
	' @std.json.decimal( 2 )
	' var price = 0.0
	' Written in quotes, as a string
	const quoted = std.json.__Quoting( std.json.__Quoted.always )
	' Written as a number, and read from either
	const number_or_quoted = std.json.__Quoting( std.json.__Quoted.maybe )
	' NaN and the infinities as the strings "NaN", "Infinity" and "-Infinity".
	' "Inf" and "-Inf" are read too
	const allow_nan = std.json.__AllowNonFinite( true, false )
	const allow_infinity = std.json.__AllowNonFinite( false, true )
	const allow_non_finite = std.json.__AllowNonFinite( true, true )
	' A float with an exponent, or without one, and with a number of digits after
	' the point, as std.json.decimal( 2 )
	const scientific = std.json.__Format( std.json.__FloatFormat.scientific )
	const decimal = std.json.__Format( std.json.__FloatFormat.decimal )
	' A float with no more digits than this, as std.json.significant_digits( 3 )
	const significant_digits = std.json.__Format( std.json.__FloatFormat.shortest )
	' A float that is -0 is written as 0, or as -0.0, and not as -0
	const negative_zero_as_zero = std.json.__Zero( std.json.__NegativeZero.zero )
	const negative_zero_as_real = std.json.__Zero( std.json.__NegativeZero.minus_zero_point_zero )
	' std.HashMap, or an array of pairs, as an object.  A pair is a std.Tuple of
	' two, a std.Entry, or a class with two members, which are all public
	const map = std.json.maps.Map( )
	' The same as an array of objects with a key and a value, such as
	' @std.json.entries( "name", "score" )
	const entries = std.json.maps.Entries( )
	' The same as an array of arrays of a key and a value
	const pairs = std.json.maps.Pairs( )
	' std.HashSet, as an array
	const set = std.json.maps.Set( )
	' The mapping worked out from a value's type
	const auto = std.json.maps.__Auto( of std.json.__NoAlternative, std.json.__AsDeclared, std.json.__NoMapping, std.json.__NoAlternative )( )

	' The same, with an enum as its text
	const __enum_text = std.json.maps.__Auto( of std.json.__NoAlternative, std.json.__EnumString, std.json.__NoMapping, std.json.__NoAlternative )( )

	' Whether the function of that name in the mapping A takes only two things,
	' and not the mapping for what is inside
	function __takes_two( A as Type const, readonly name as String ) as Boolean
		var alone = false
		foreach f in std.refl.member_functions( A )
			if f.name = name then
				foreach o in std.refl.overloads( f )
					when std.refl.parameter_count( o ) = 2 then
						alone = true
					endwhen
				next
			endif
		next
		return alone
	endfunction

	' Whether the write of the mapping A takes only where to write and the value
	function __writes_alone( A as Type const ) as Boolean
		return std.json.__takes_two( A, "write" )
	endfunction

	' Whether the parse of the mapping A takes only the type and the reader
	function __reads_alone( A as Type const ) as Boolean
		return std.json.__takes_two( A, "parse" )
	endfunction

	' Whether every mapping of the list L is for something in a T
	function __check_call_reaches( T as Type const, L as Type const ) as Boolean
		when L is std.json.__NoMapping then
			return true
		else
			var list as L
			alias H = std.refl.typeof( list.head )
			alias R = std.refl.typeof( list.tail )
			if not std.json.__reaches( T, H ) then
				std.compile_error( "std.json: a call has the mapping " + std.refl.typename( H ) + ", which takes nothing in its " + std.refl.typename( T ) )
			endif
			return std.json.__check_call_reaches( T, R )
		endwhen
	endfunction

	' The mapping of a value of type T as a call gives it, which follows the
	' rules of a member's annotations.  mode is how enums are written, number is
	' the number mapping of the options so far, list is the value mappings, and
	' seen is the kinds of option that there have been
	function __call_mapping( T as Type const, mode, number, list, seen )
		alias Mode = std.refl.typeof( mode )
		alias Number = std.refl.typeof( number )
		alias Seen = std.refl.typeof( seen )
		when Number is std.json.__NoMapping then
			var chosen = list
		else
			when not std.json.__reaches( T, std.json.maps.Number ) then
				const no_numbers = std.json.__refuse( "std.json: a call has an option for numbers, and its " + std.refl.typename( T ) + " holds none" )
			elsewhen ( std.json.__is_listed( Seen, std.json.__AllowNonFinite ) or std.json.__is_listed( Seen, std.json.__Format ) or std.json.__is_listed( Seen, std.json.__Zero ) ) and not std.json.__reaches( T, std.json.maps.__Floats ) then
				const no_floats = std.json.__refuse( "std.json: a call has an option for floats, and its " + std.refl.typename( T ) + " holds none" )
			endwhen
			var chosen = std.json.__link( number, list )
		endwhen
		when Mode is std.json.__AsDeclared then
			' Enums are written as their types say
		elsewhen not std.json.__has_enum( T ) then
			const no_enum = std.json.__refuse( "std.json: a call has enum_string, and its " + std.refl.typename( T ) + " holds no enum" )
		endwhen
		alias List = std.refl.typeof( list )
		const reached = std.json.__check_call_reaches( T, List )
		var mapping = std.json.maps.__Auto( of std.json.__NoAlternative, Mode, std.refl.typeof( chosen ), std.json.__NoAlternative )( )
		mapping.chosen = chosen
		return mapping
	endfunction

	function __call_mapping( T as Type const, mode, number, list, seen, first, ...rest )
		alias A = std.refl.typeof( first )
		alias Mode = std.refl.typeof( mode )
		alias Number = std.refl.typeof( number )
		alias Seen = std.refl.typeof( seen )
		alias List = std.refl.typeof( list )
		when A is std.json.maps.Tagged then
			const no_object = std.json.__refuse( "std.json: tagged takes its tag from the class that has the variant, so it goes on a member, not on a call" )
			return std.json.__call_mapping( T, mode, number, list, seen, ...rest )
		elsewhen std.refl.is_instantiation_of( A, std.json.use ) then
			const not_here = std.json.__refuse( "std.json: a call is given the alternative itself, such as to_json( value, ShortFoo ), and not use( of )" )
			return std.json.__call_mapping( T, mode, number, list, seen, ...rest )
		elsewhen std.json.__is_value_mapping( A ) then
			when std.json.__is_listed( List, A ) then
				const twice = std.json.__refuse( "std.json: a call has " + std.refl.typename( A ) + " twice" )
			elsewhen A is std.json.maps.Intrusive then
				const tag_key = std.json.__check_tag_key( T, first.tag )
			endwhen
			return std.json.__call_mapping( T, mode, number, std.json.__link( first, list ), seen, ...rest )
		elsewhen std.json.__is_number_option( A ) then
			' allow_nan and allow_infinity add to each other
			when A is std.json.__AllowNonFinite then
				' These add to each other
			elsewhen std.json.__is_listed( Seen, A ) then
				const clash = std.json.__refuse( "std.json: a call has two options that are each other's opposite, or one twice, of " + std.refl.typename( A ) )
			endwhen
			when Number is std.json.__NoMapping then
				var options as std.json.maps.Number
			else
				var options = number
			endwhen
			std.json.__add_option( options, first )
			return std.json.__call_mapping( T, mode, options, list, std.json.__link( first, seen ), ...rest )
		elsewhen A is std.json.__EnumString or A is std.json.__EnumStringOrNumber then
			when Mode is std.json.__AsDeclared then
				' The first of them
			else
				const two_modes = std.json.__refuse( "std.json: a call has more than one of enum_string and enum_string_or_number" )
			endwhen
			return std.json.__call_mapping( T, first, number, list, seen, ...rest )
		else
			const unknown = std.json.__refuse( "std.json: a call is given " + std.refl.typename( A ) + ", which is not a mapping or an option" )
			return std.json.__call_mapping( T, mode, number, list, seen, ...rest )
		endwhen
	endfunction

	' The same from nothing
	function __mapped( T as Type const, first, ...rest )
		return std.json.__call_mapping( T, std.json.__AsDeclared( ), std.json.__NoMapping( ), std.json.__NoMapping( ), std.json.__NoMapping( ), first, ...rest )
	endfunction

	' value as minified JSON text
	unsafe function to_json( readonly value ) as String
		var out = std.json.Output( of Byte[] )( Byte[0] )
		std.json.auto.write( out, value )
		return String( out.out, std.optimization.promise_valid_data )
	endfunction

	' The same, with the alternative mapping M wherever its type appears
	unsafe function to_json( readonly value, M as Type const ) as String
		alias T = std.refl.typeof( value )
		const checked = std.json.__check_alternative( T, M )
		var out = std.json.Output( of Byte[] )( Byte[0] )
		std.json.maps.__Auto( of std.json.__NoAlternative, std.json.__AsDeclared, std.json.__NoMapping, M )( ).write( out, value )
		return String( out.out, std.optimization.promise_valid_data )
	endfunction

	' The same with mappings and options for this value, as a member's
	' annotations
	unsafe function to_json( readonly value, readonly first, ...rest ) as String
		alias T = std.refl.typeof( value )
		var out = std.json.Output( of Byte[] )( Byte[0] )
		std.json.__mapped( T, first, ...rest ).write( out, value )
		return String( out.out, std.optimization.promise_valid_data )
	endfunction

	' value as minified JSON, to the end of a sink
	function write( of Out )( sink as Out mutable, readonly value )
		var out = std.json.Output( of Out )( )
		std.swap( out.out, sink )
		std.json.auto.write( out, value )
		std.swap( out.out, sink )
	endfunction

	function write( of Out )( sink as Out mutable, readonly value, readonly first, ...rest )
		alias T = std.refl.typeof( value )
		var out = std.json.Output( of Out )( )
		std.swap( out.out, sink )
		std.json.__mapped( T, first, ...rest ).write( out, value )
		std.swap( out.out, sink )
	endfunction

	' The value of type T that source holds as JSON text, and nothing else.  A
	' String, Byte[], View( of Byte[] ),
	' MutableView( of Byte[] ), Char8[] or std.io.MappedFile is a source
	function from_json( T as Type const, readonly source ) as T
		return std.Source( of std.refl.typeof( source ) )( ).read( source, function( bytes )
			var reader = std.json.SimdReader( bytes )
			var result = std.json.auto.parse( T, reader )
			reader.finish( )
			return result
		endfunction )
	endfunction

	' The same, with the alternative mapping M wherever its type appears
	function from_json( T as Type const, readonly source, M as Type const ) as T
		const checked = std.json.__check_alternative( T, M )
		return std.Source( of std.refl.typeof( source ) )( ).read( source, function( bytes )
			var reader = std.json.SimdReader( bytes )
			var result = std.json.maps.__Auto( of std.json.__NoAlternative, std.json.__AsDeclared, std.json.__NoMapping, M )( ).parse( T, reader )
			reader.finish( )
			return result
		endfunction )
	endfunction

	' The same with mappings and options for the value
	function from_json( T as Type const, readonly source, readonly first, ...rest ) as T
		var mapping = std.json.__mapped( T, first, ...rest )
		return std.Source( of std.refl.typeof( source ) )( ).read( source, function( bytes )
			var reader = std.json.SimdReader( bytes )
			var result = mapping.parse( T, reader )
			reader.finish( )
			return result
		endfunction )
	endfunction

	' Stops the compile with message, when it is used to make a CONST
	function __refuse( readonly message as String ) as Boolean
		std.compile_error( message )
		return true
	endfunction

	' A key as it goes between quotes
	function __escaped( text as String ) as String
		var result as Byte[]
		foreach byte in std.as_bytes( text )
			var unit = byte as UInt8
			if unit < std.json.__ascii.space then
				std.compile_error( "a std.json.name cannot have control characters" )
			endif
			if unit = std.json.__ascii.quote or unit = std.json.__ascii.backslash then
				result.append( std.json.__ascii.backslash as Byte )
			endif
			result.append( byte )
		next
		return String( result )
	endfunction

	' How many members say something to std.json, which opts their class in
	function __annotated_members( T as Type const ) as Int64
		var count = 0
		foreach m in std.refl.all_members( T )
			when std.refl.has_annotation( m, std.json.name ) or std.refl.has_annotation( m, std.json.__Ignored ) or std.refl.has_annotation( m, std.json.__WriteNull ) or std.refl.has_annotation( m, std.json.__Default ) or std.refl.has_annotation( m, std.json.__EnumString ) or std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
				count = count + 1
			elsewhen ( std.json.__any_member_mapping( T ) and std.json.__member_has_mapping( T, m.name ) ) or std.json.__member_has_use( T, m.name ) or ( std.json.__any_member_option( T ) and std.json.__member_has_option( T, m.name ) ) then
				count = count + 1
			endwhen
		next
		return count
	endfunction

	function __constructors( T as Type const ) as Int64
		var count = 0
		foreach c in std.refl.all_constructors( T )
			_ = c.name
			count = count + 1
		next
		return count
	endfunction

	' What a class is read from: the member lines of the block M, or with none,
	' the members of T.  Each is an item, known by its number
	function __item_count( T as Type const, M as Type const ) as Int64
		when std.refl.member_line_count( M ) <> 0 then
			return std.refl.member_line_count( M )
		else
			return std.refl.all_member_count( T )
		endwhen
	endfunction

	' Whether item number index is given to the constructor: every line, or
	' member that is read, and an ignored one that has a default
	function __is_argument( T as Type const, M as Type const, index as Int64 ) as Boolean
		when std.refl.member_line_count( M ) <> 0 then
			foreach line in std.refl.member_lines( M )
				if line.index = index then
					return not std.refl.has_annotation( line, std.json.__Ignored ) or std.refl.has_annotation( line, std.json.__Default )
				endif
			next
		else
			foreach m in std.refl.all_members( T )
				if m.index = index then
					when std.refl.has_annotation( m, std.json.__Ignored ) then
						return std.refl.has_annotation( m, std.json.__Default )
					else
						return std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m )
					endwhen
				endif
			next
		endwhen
		return false
	endfunction

	' The item of constructor argument number n, or -1 when there are only n
	function __argument_item( T as Type const, M as Type const, n as Int64 ) as Int64
		var found = 0
		for index = 0 to std.json.__item_count( T, M )
			if std.json.__is_argument( T, M, index ) then
				if found = n then
					return index
				endif
				found = found + 1
			endif
		next
		return -1
	endfunction

	' Whether T( ...members ) takes what the lines name: every member, in order
	function __lines_are_members( T as Type const, M as Type const ) as Boolean
		if std.refl.member_line_count( M ) <> std.refl.all_member_count( T ) then
			return false
		endif
		foreach line in std.refl.member_lines( M )
			foreach m in std.refl.all_members( T )
				if m.index = line.index and m.name <> line.name then
					return false
				endif
			next
		next
		return true
	endfunction

	' An ignored member that nothing gives the constructor
	function __ignored_without_default( T as Type const, M as Type const ) as Boolean
		for index = 0 to std.json.__item_count( T, M )
			if not std.json.__is_argument( T, M, index ) then
				return true
			endif
		next
		return false
	endfunction

	' A default_value as the type of its member.  One that does not fit is a
	' compile error
	function __as_default( V as Type const, readonly value ) as V
		alias D = std.refl.typeof( value )
		when D is V then
			return value
		elsewhen std.refl.is_customized( std.Nullable( of V ) ) then
			alias Held = std.Nullable( of V ).Value
			var point as std.Nullable( of V )
			return point.construct_value( std.json.__as_default( Held, value ) )
		elsewhen ( __is_integer( D ) and ( __is_integer( V ) or __is_float( V ) ) ) or ( __is_float( D ) and __is_float( V ) ) then
			return value as V
		else
			const wrong = std.json.__refuse( "a std.json.default_value of " + std.refl.typename( D ) + " is for a member of " + std.refl.typename( V ) )
		endwhen
	endfunction

	' Converts a default while compiling, when it is used to make a CONST
	function __check_default( V as Type const, readonly value ) as Boolean
		_ = std.json.__as_default( V, value )
		return true
	endfunction

	' Whether a value of T can hold one of Target.  seen has the names of the
	' types already looked in, as a class can hold itself
	function __holds( T as Type const, Target as Type const, seen as String[] mutable ) as Boolean
		when T is Target then
			return true
		elsewhen std.refl.is_customized( std.json.Mapping( of T ) ) then
			return std.json.__holds_items( T, std.json.Mapping( of T ), Target, seen )
		elsewhen T is String or T is Boolean or __is_integer( T ) or __is_float( T ) then
			return false
		elsewhen std.json.__is_view( T ) then
			alias E = std.refl.typeof( std.refl.value( T )[0] )
			return std.json.__holds( E, Target, seen )
		elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
			alias Value = std.Nullable( of T ).Value
			return std.json.__holds( Value, Target, seen )
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			return std.json.__holds( std.refl.elementtype( T ), Target, seen )
		elsewhen std.refl.is_class( T ) then
			return std.json.__holds_items( T, std.json.__NoBlock, Target, seen )
		elsewhen std.refl.is_variant( T ) then
			foreach name in seen
				if name = std.refl.typename( T ) then
					return false
				endif
			next
			seen.append( std.refl.typename( T ) )
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_payload( alt ) then
					alias P = std.refl.typeof( alt )
					if std.json.__holds( P, Target, seen ) then
						return true
					endif
				endwhen
			next
			return false
		else
			return false
		endwhen
	endfunction

	' The same for a class written as the block M says
	function __holds_items( T as Type const, M as Type const, Target as Type const, seen as String[] mutable ) as Boolean
		foreach name in seen
			if name = std.refl.typename( T ) then
				return false
			endif
		next
		seen.append( std.refl.typename( T ) )
		when std.json.__mapping_count( M ) <> 0 then
			when std.json.__has_values( M ) then
				alias Item = M.Values
				return std.json.__holds( Item, Target, seen )
			else
				' The block does not say what the mapping holds
				return true
			endwhen
		endwhen
		when std.json.__includes_members( T, M ) then
			foreach m in std.refl.all_members( T )
				when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
					alias V = std.refl.typeof( m )
					if std.json.__holds( V, Target, seen ) then
						return true
					endif
				endwhen
			next
		endwhen
		foreach item in std.refl.block_items( M )
			when not std.refl.has_annotation( item, std.json.__Ignored ) then
				when std.refl.is_member_line( item ) then
					alias L = std.refl.typeof( item )
					if std.json.__holds( L, Target, seen ) then
						return true
					endif
				elsewhen item.name <> "construct" then
					alias R = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
					if std.json.__holds( R, Target, seen ) then
						return true
					endif
				endwhen
			endwhen
		next
		return false
	endfunction

	' What is written before the first member, or nothing for a single value
	function __head( bare as Boolean, readonly key as String ) as String
		if bare then
			return ""
		endif
		return "{\"" + key + "\":"
	endfunction

	' Stops the compile when the alternative mapping M is for a type that a
	' value of T cannot hold, as it would do nothing
	function __check_alternative( T as Type const, M as Type const ) as Boolean
		var seen as String[]
		alias Target = std.refl.customized_type( M )
		if not std.json.__holds( T, Target, seen ) then
			std.compile_error( "std.json: an alternative mapping for " + std.refl.typename( Target ) + " is used where " + std.refl.typename( T ) + " is, which cannot hold one" )
		endif
		return true
	endfunction

	' Whether a value of T is an enum, or holds them as array elements or as the values of a map or a
	' nullable value, which is as far as a member's enum_string reaches
	function __has_enum( T as Type const ) as Boolean
		when std.refl.is_enum( T ) then
			return true
		elsewhen std.refl.is_instantiation_of( T, std.Tuple ) and not std.refl.is_customized( std.json.Mapping( of T ) ) then
			foreach m in std.refl.all_members( T )
				alias V = std.refl.typeof( m )
				if std.json.__has_enum( V ) then
					return true
				endif
			next
			return false
		elsewhen std.refl.is_customized( std.json.Mapping( of T ) ) then
			alias M = std.json.Mapping( of T )
			when std.json.__mapping_count( M ) = 0 then
				return false
			elsewhen std.json.__has_values( M ) then
				alias Item = M.Values
				return std.json.__has_enum( Item )
			else
				' The block does not say what the mapping holds
				return true
			endwhen
		elsewhen T is String then
			return false
		elsewhen std.json.__is_view( T ) then
			alias E = std.refl.typeof( std.refl.value( T )[0] )
			return std.json.__has_enum( E )
		elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
			alias Value = std.Nullable( of T ).Value
			return std.json.__has_enum( Value )
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			return std.json.__has_enum( std.refl.elementtype( T ) )
		else
			return false
		endwhen
	endfunction

	' A member of T whose value is a V has enum_string, as text says, or
	' enum_string_or_number, as either says
	function __check_enum_member( T as Type const, V as Type const, text as Boolean, either as Boolean ) as Boolean
		if text and either then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has both enum_string and enum_string_or_number" )
		endif
		if not std.json.__has_enum( V ) then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has enum_string, and its " + std.refl.typename( V ) + " holds no enum" )
		endif
		return true
	endfunction

	' Each enumerator of E has to have another text
	function __check_enum_names( E as Type const ) as Boolean
		var names as String[]
		foreach e in std.refl.enumerators( E )
			when std.refl.has_annotation( e, std.json.name ) then
				names.append( std.refl.annotation( e, std.json.name ).value )
			else
				names.append( e.name )
			endwhen
		next
		for first = 0 to names.size( )
			for second = first + 1 to names.size( )
				if names[first] = names[second] then
					std.compile_error( "std.json: " + std.refl.typename( E ) + " has two enumerators with the text \"" + names[first] + "\"" )
				endif
			next
		next
		return true
	endfunction

	' Whether an annotation is a value mapping, which writes and reads a whole
	' value itself
	function __is_value_mapping( A as Type const ) as Boolean
		return std.refl.has_member( A, "write" ) or std.refl.has_member( A, "parse" )
	endfunction

	' Whether the block M says what its value mapping holds, with an alias, which
	' has_member does not see
	function __has_values( M as Type const ) as Boolean
		return std.refl.is_valid( std.refl.typename( M.Values ) )
	endfunction

	' How many value mappings the block M is annotated with
	function __mapping_count( M as Type const ) as Int64
		var count = 0
		foreach a in std.refl.annotations( M )
			alias A = std.refl.typeof( a )
			when std.json.__is_value_mapping( A ) then
				count = count + 1
			endwhen
		next
		return count
	endfunction

	' Stops the compile for what would be silently wrong in the block M, which
	' leaves a T to a value mapping
	function __check_mapped( T as Type const, M as Type const ) as Boolean
		_ = std.json.__check_no_member_annotations( T )
		_ = std.json.__check_no_member_annotations( M )
		_ = std.json.__check_no_fields( T, M )
		when std.refl.has_annotation( T, std.json.__Strict ) or std.refl.has_annotation( M, std.json.__Strict ) then
			std.compile_error( "std.json: " + std.refl.typename( T ) + " is strict, which is for an object, and its block leaves it to a value mapping" )
		endwhen
		when std.json.__is_as_value( T, M ) then
			std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, and its block leaves it to a value mapping" )
		endwhen
		foreach a in std.refl.annotations( M )
			alias A = std.refl.typeof( a )
			when A is std.json.maps.Intrusive then
				_ = std.json.__check_tag_key( T, a.tag )
			endwhen
			when A is std.json.maps.Tagged then
				std.compile_error( "std.json: tagged takes its tag from the class that has the variant, so it goes on a member, not on the block for " + std.refl.typename( T ) )
			endwhen
		next
		if std.json.__mapping_count( M ) > 1 then
			std.compile_error( "std.json: the block for " + std.refl.typename( T ) + " has more than one value mapping" )
		endif
		if std.refl.member_line_count( M ) <> 0 then
			std.compile_error( "std.json: a value mapping writes the whole of " + std.refl.typename( T ) + ", so its block cannot have member lines" )
		endif
		foreach item in std.refl.block_items( M )
			std.compile_error( "std.json: a value mapping writes the whole of " + std.refl.typename( T ) + ", so " + item.name + " would not be used; make it private" )
		next
		return true
	endfunction

	' The value mappings of one member, as a list that std.json.__NoMapping ends.
	' Each is used for what it takes in the member's value
	class __Mappings( of Head, Tail )
		var head as Head
		var tail as Tail
	endclass

	function __link( head, tail )
		var result as std.json.__Mappings( of std.refl.typeof( head ), std.refl.typeof( tail ) )
		result.head = head
		result.tail = tail
		return result
	endfunction

	' Whether the list L has a mapping of type A
	function __is_listed( L as Type const, A as Type const ) as Boolean
		when L is std.json.__NoMapping then
			return false
		else
			var list as L
			alias H = std.refl.typeof( list.head )
			alias R = std.refl.typeof( list.tail )
			return A is H or std.json.__is_listed( R, A )
		endwhen
	endfunction

	' How many of the list L are for a T
	function __applying( T as Type const, L as Type const ) as Int64
		when L is std.json.__NoMapping then
			return 0
		else
			var list as L
			alias H = std.refl.typeof( list.head )
			alias R = std.refl.typeof( list.tail )
			var count = std.json.__applying( T, R )
			if std.json.__applies( T, H ) then
				count = count + 1
			endif
			return count
		endwhen
	endfunction

	function __check_one_applies( T as Type const, L as Type const ) as Boolean
		when std.json.__applying( T, L ) > 1 then
			std.compile_error( "std.json: two annotations of a member are both for its " + std.refl.typename( T ) )
		endwhen
		return true
	endfunction

	' The one of the list that is for a T
	function __taken( T as Type const, list )
		alias H = std.refl.typeof( list.head )
		when std.json.__applies( T, H ) then
			return list.head
		else
			return std.json.__taken( T, list.tail )
		endwhen
	endfunction

	' The list without the one that is for a T
	function __without( T as Type const, list )
		alias H = std.refl.typeof( list.head )
		when std.json.__applies( T, H ) then
			return list.tail
		else
			return std.json.__link( list.head, std.json.__without( T, list.tail ) )
		endwhen
	endfunction

	' Whether A is the next value mapping of the member to add to the list L: the
	' first by name of those that are not in it
	function __is_next_member( T as Type const, name as String const, L as Type const, A as Type const ) as Boolean
		when std.refl.can_evaluate( name ) then
			when not std.json.__is_value_mapping( A ) or std.json.__is_listed( L, A ) then
				return false
			else
				foreach m in std.refl.all_members( T )
					when m.name = name then
						foreach b in std.refl.annotations( m )
							alias B = std.refl.typeof( b )
							when std.json.__is_value_mapping( B ) and not std.json.__is_listed( L, B ) then
								if std.refl.typename( B ) < std.refl.typename( A ) then
									return false
								endif
							endwhen
						next
					endwhen
				next
				return true
			endwhen
		else
			return false
		endwhen
	endfunction

	function __has_next_member( T as Type const, name as String const, L as Type const ) as Boolean
		when std.refl.can_evaluate( name ) then
			foreach m in std.refl.all_members( T )
				when m.name = name then
					foreach b in std.refl.annotations( m )
						alias B = std.refl.typeof( b )
						when std.json.__is_value_mapping( B ) and not std.json.__is_listed( L, B ) then
							return true
						endwhen
					next
				endwhen
			next
			return false
		else
			return false
		endwhen
	endfunction

	function __gather_member( T as Type const, name as String const, list )
		when std.refl.can_evaluate( name ) then
			alias L = std.refl.typeof( list )
			when not std.json.__has_next_member( T, name, L ) then
				return list
			else
				foreach m in std.refl.all_members( T )
					when m.name = name then
						foreach b in std.refl.annotations( m )
							alias B = std.refl.typeof( b )
							when std.json.__is_next_member( T, name, L, B ) then
								return std.json.__gather_member( T, name, std.json.__link( b, list ) )
							endwhen
						next
					endwhen
				next
			endwhen
		endwhen
	endfunction

	' The value mappings and number options of the member
	function __member_mappings( T as Type const, name as String const )
		when std.refl.can_evaluate( name ) then
			when std.json.__member_has_option( T, name ) then
				return std.json.__gather_member( T, name, std.json.__link( std.json.__member_options( T, name ), std.json.__NoMapping( ) ) )
			else
				return std.json.__gather_member( T, name, std.json.__NoMapping( ) )
			endwhen
		endwhen
	endfunction

	' Whether A is the next value mapping of the item to add to the list L: the
	' first by name of those that are not in it
	function __is_next_item( M as Type const, name as String const, L as Type const, A as Type const ) as Boolean
		when std.refl.can_evaluate( name ) then
			when not std.json.__is_value_mapping( A ) or std.json.__is_listed( L, A ) then
				return false
			else
				foreach m in std.refl.block_items( M )
					when m.name = name then
						foreach b in std.refl.annotations( m )
							alias B = std.refl.typeof( b )
							when std.json.__is_value_mapping( B ) and not std.json.__is_listed( L, B ) then
								if std.refl.typename( B ) < std.refl.typename( A ) then
									return false
								endif
							endwhen
						next
					endwhen
				next
				return true
			endwhen
		else
			return false
		endwhen
	endfunction

	function __has_next_item( M as Type const, name as String const, L as Type const ) as Boolean
		when std.refl.can_evaluate( name ) then
			foreach m in std.refl.block_items( M )
				when m.name = name then
					foreach b in std.refl.annotations( m )
						alias B = std.refl.typeof( b )
						when std.json.__is_value_mapping( B ) and not std.json.__is_listed( L, B ) then
							return true
						endwhen
					next
				endwhen
			next
			return false
		else
			return false
		endwhen
	endfunction

	function __gather_item( M as Type const, name as String const, list )
		when std.refl.can_evaluate( name ) then
			alias L = std.refl.typeof( list )
			when not std.json.__has_next_item( M, name, L ) then
				return list
			else
				foreach m in std.refl.block_items( M )
					when m.name = name then
						foreach b in std.refl.annotations( m )
							alias B = std.refl.typeof( b )
							when std.json.__is_next_item( M, name, L, B ) then
								return std.json.__gather_item( M, name, std.json.__link( b, list ) )
							endwhen
						next
					endwhen
				next
			endwhen
		endwhen
	endfunction

	' The value mappings and number options of the item
	function __item_mappings( M as Type const, name as String const )
		when std.refl.can_evaluate( name ) then
			when std.json.__item_has_option( M, name ) then
				return std.json.__gather_item( M, name, std.json.__link( std.json.__item_options( M, name ), std.json.__NoMapping( ) ) )
			else
				return std.json.__gather_item( M, name, std.json.__NoMapping( ) )
			endwhen
		endwhen
	endfunction

	' Whether the value mapping C, which a member has, is the one for a T.  One
	' with takes says which types it is for, and is used for the first that is,
	' going down through nullable values, arrays and maps.  Any other is for the
	' member's own type
	function __applies( T as Type const, C as Type const ) as Boolean
		when C is std.json.__NoMapping then
			return false
		elsewhen std.refl.is_instantiation_of( C, std.json.__Mappings ) then
			var list as C
			alias H = std.refl.typeof( list.head )
			alias R = std.refl.typeof( list.tail )
			return std.json.__applies( T, H ) or std.json.__applies( T, R )
		elsewhen std.refl.has_member( C, "takes" ) then
			var mapping as C
			return mapping.takes( T )
		else
			return true
		endwhen
	endfunction

	' Whether there is anything in a T that the value mapping C is for
	function __reaches( T as Type const, C as Type const ) as Boolean
		when std.json.__applies( T, C ) then
			return true
		elsewhen std.refl.is_instantiation_of( T, std.Tuple ) and not std.refl.is_customized( std.json.Mapping( of T ) ) then
			foreach m in std.refl.all_members( T )
				alias V = std.refl.typeof( m )
				if std.json.__reaches( V, C ) then
					return true
				endif
			next
			return false
		elsewhen std.refl.is_customized( std.json.Mapping( of T ) ) then
			alias M = std.json.Mapping( of T )
			when std.json.__mapping_count( M ) <> 0 and std.json.__has_values( M ) then
				alias Item = M.Values
				return std.json.__reaches( Item, C )
			else
				return false
			endwhen
		elsewhen T is String then
			return false
		elsewhen std.json.__is_view( T ) then
			alias E = std.refl.typeof( std.refl.value( T )[0] )
			return std.json.__reaches( E, C )
		elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
			alias Value = std.Nullable( of T ).Value
			return std.json.__reaches( Value, C )
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			return std.json.__reaches( std.refl.elementtype( T ), C )
		else
			return false
		endwhen
	endfunction

	' Whether a T is a view of elements that something else has, which is only
	' written
	function __is_view( T as Type const ) as Boolean
		return std.refl.is_instantiation_of( T, std.View ) or std.refl.is_instantiation_of( T, std.MutableView )
	endfunction

	' Whether a T is an array of Byte with one size, which is a base64 string
	function __is_bytes( T as Type const ) as Boolean
		when std.refl.is_valid( std.refl.rank( T ) ) then
			when std.refl.rank( T ) = 1 then
				alias E = std.refl.elementtype( T )
				return E is Byte
			else
				return false
			endwhen
		else
			return false
		endwhen
	endfunction

	' Whether a T is a key and a value: a std.Entry, or a std.Tuple or a class
	' with two members and no others
	function __is_pair( T as Type const ) as Boolean
		when std.refl.is_instantiation_of( T, std.Entry ) then
			return true
		elsewhen std.refl.is_class( T ) then
			return std.refl.all_member_count( T ) = 2 and ( std.refl.is_instantiation_of( T, std.Tuple ) or std.refl.member_count( T ) = 2 )
		else
			return false
		endwhen
	endfunction

	' Whether a T is what the mappings of keys and values are for: a std.HashMap,
	' or an array of pairs that can grow
	function __is_associative( T as Type const ) as Boolean
		when std.refl.is_instantiation_of( T, std.HashMap ) then
			return true
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			when std.refl.rank( T ) = 1 and not std.refl.is_fixed_array( T ) then
				return std.json.__is_pair( std.refl.elementtype( T ) )
			else
				return false
			endwhen
		else
			return false
		endwhen
	endfunction

	' A member of T whose value is a V picks the value mapping C
	function __check_member_mapping( T as Type const, V as Type const, C as Type const ) as Boolean
		if not std.json.__reaches( V, C ) then
			std.compile_error( "std.json: a member of " + std.refl.typename( T ) + " has the mapping " + std.refl.typename( C ) + ", which takes nothing in its " + std.refl.typename( V ) )
		endif
		return true
	endfunction

	' Whether the member of T with this name has a use( of )
	function __member_has_use( T as Type const, name as String ) as Boolean
		foreach m in std.refl.all_members( T )
			if m.name = name then
				foreach a in std.refl.annotations( m )
					alias A = std.refl.typeof( a )
					when std.refl.is_instantiation_of( A, std.json.use ) then
						return true
					endwhen
				next
			endif
		next
		return false
	endfunction

	' Whether any member of T, or line or function of the block M, picks a value
	' mapping.  It is asked first, as it is worked out once for a class, and what
	' asks about one member is worked out for each
	function __any_member_mapping( T as Type const ) as Boolean
		foreach m in std.refl.all_members( T )
			foreach a in std.refl.annotations( m )
				alias A = std.refl.typeof( a )
				when std.json.__is_value_mapping( A ) then
					return true
				endwhen
			next
		next
		return false
	endfunction

	function __any_item_mapping( M as Type const ) as Boolean
		foreach item in std.refl.block_items( M )
			foreach a in std.refl.annotations( item )
				alias A = std.refl.typeof( a )
				when std.json.__is_value_mapping( A ) then
					return true
				endwhen
			next
		next
		return false
	endfunction

	' Whether the member of T with this name picks a value mapping
	function __member_has_mapping( T as Type const, name as String ) as Boolean
		foreach m in std.refl.all_members( T )
			if m.name = name then
				foreach a in std.refl.annotations( m )
					alias A = std.refl.typeof( a )
					when std.json.__is_value_mapping( A ) then
						return true
					endwhen
				next
			endif
		next
		return false
	endfunction

	' The same for a line or function of the block M
	function __item_has_mapping( M as Type const, name as String ) as Boolean
		foreach item in std.refl.block_items( M )
			if item.name = name then
				foreach a in std.refl.annotations( item )
					alias A = std.refl.typeof( a )
					when std.json.__is_value_mapping( A ) then
						return true
					endwhen
				next
			endif
		next
		return false
	endfunction

	' Whether T is written as one value, as its annotation or the block M's says
	function __is_as_value( T as Type const, M as Type const ) as Boolean
		return std.refl.has_annotation( T, std.json.__AsValue ) or std.refl.has_annotation( M, std.json.__AsValue )
	endfunction

	' How many functions of the block M are written
	function __function_count( M as Type const ) as Int64
		var count = 0
		foreach item in std.refl.block_items( M )
			when not std.refl.is_member_line( item ) and not std.refl.has_annotation( item, std.json.__Ignored ) then
				if item.name <> "construct" then
					count = count + 1
				endif
			endwhen
		next
		return count
	endfunction

	' Whether the members of T are written: there are no member lines that name
	' them, and it is not a single value that a function of the block gives
	function __includes_members( T as Type const, M as Type const ) as Boolean
		return std.refl.member_line_count( M ) = 0 and ( not std.json.__is_as_value( T, M ) or std.json.__function_count( M ) = 0 )
	endfunction

	' The number of the item that a single value T is made from, among its
	' member lines, or with none, its members
	function __value_item( T as Type const, M as Type const ) as Int64
		var result = -1
		when std.refl.member_line_count( M ) <> 0 then
			foreach line in std.refl.member_lines( M )
				when not std.refl.has_annotation( line, std.json.__Ignored ) then
					result = line.index
				endwhen
			next
		else
			foreach m in std.refl.all_members( T )
				when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
					result = m.index
				endwhen
			next
		endwhen
		return result
	endfunction

	' A single value T has one thing to write
	function __check_as_value( T as Type const, M as Type const ) as Boolean
		when std.refl.has_annotation( T, std.json.__Strict ) or std.refl.has_annotation( M, std.json.__Strict ) then
			std.compile_error( "std.json: " + std.refl.typename( T ) + " is strict, which is for an object, and is as_value" )
		endwhen
		var count = 0
		when std.json.__includes_members( T, M ) then
			foreach m in std.refl.all_members( T )
				when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
					when std.refl.has_annotation( m, std.json.name ) or std.refl.has_annotation( m, std.json.__WriteNull ) or std.refl.has_annotation( m, std.json.__Default ) then
						std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, so " + m.name + " has no key, and cannot have an annotation about one" )
					endwhen
					foreach a in std.refl.annotations( m )
						alias A = std.refl.typeof( a )
						when A is std.json.maps.Tagged then
							std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, so " + m.name + " has no object for a tag" )
						endwhen
					next
					count = count + 1
				endwhen
			next
		endwhen
		foreach item in std.refl.block_items( M )
			when not std.refl.has_annotation( item, std.json.__Ignored ) and ( std.refl.is_member_line( item ) or item.name <> "construct" ) then
				when std.refl.has_annotation( item, std.json.name ) or std.refl.has_annotation( item, std.json.__WriteNull ) or std.refl.has_annotation( item, std.json.__Default ) then
					std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, so " + item.name + " has no key, and cannot have an annotation about one" )
				endwhen
				foreach a in std.refl.annotations( item )
					alias A = std.refl.typeof( a )
					when A is std.json.maps.Tagged then
						std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, so " + item.name + " has no object for a tag" )
					endwhen
				next
				count = count + 1
			endwhen
		next
		if count <> 1 then
			std.compile_error( "std.json: " + std.refl.typename( T ) + " is as_value, which needs exactly one member or function to write, and it has " + ( count as String ) )
		endif
		return true
	endfunction

	' Stops the compile for a std.json annotation on the whole of S, where it
	' would do nothing
	function __check_no_member_annotations( S as Type const ) as Boolean
		when std.refl.has_annotation( S, std.json.name ) or std.refl.has_annotation( S, std.json.__Ignored ) or std.refl.has_annotation( S, std.json.__WriteNull ) or std.refl.has_annotation( S, std.json.__Default ) or std.refl.has_annotation( S, std.json.__EnumString ) or std.refl.has_annotation( S, std.json.__EnumStringOrNumber ) then
			std.compile_error( "std.json: " + std.refl.typename( S ) + " has an annotation that goes on a member" )
		endwhen
		foreach a in std.refl.annotations( S )
			alias A = std.refl.typeof( a )
			when std.refl.is_instantiation_of( A, std.json.use ) or std.json.__is_number_option( A ) then
				std.compile_error( "std.json: " + std.refl.typename( S ) + " has an annotation that goes on a member" )
			endwhen
		next
		return true
	endfunction

	' A public field of a block is not in the JSON, and is most likely meant to
	' name a member, which has no type
	function __check_no_fields( T as Type const, M as Type const ) as Boolean
		foreach m in std.refl.all_members( M )
			when not std.refl.is_private( m ) then
				foreach own in std.refl.all_members( T )
					if own.name = m.name then
						std.compile_error( "std.json: var " + m.name + " declares a new field on the block for " + std.refl.typename( T ) + ", and leaves the member " + m.name + " alone, so its annotations do nothing; to name the member, write member " + m.name )
					endif
				next
				std.compile_error( "std.json: the block for " + std.refl.typename( T ) + " has the public field " + m.name + ", which is not in the JSON; make it private" )
			endwhen
		next
		return true
	endfunction

	' Stops the compile for what would be silently wrong in the mapping of T, as
	' the block M says, or with __NoBlock, from its members
	function __check_mapping( T as Type const, M as Type const ) as Boolean
		when std.json.__mapping_count( T ) <> 0 then
			std.compile_error( "std.json: " + std.refl.typename( T ) + " has a value mapping, which goes on a member or a customize block" )
		endwhen
		_ = std.json.__check_no_member_annotations( T )
		_ = std.json.__check_no_member_annotations( M )
		_ = std.json.__check_no_fields( T, M )
		when std.refl.has_annotation( M, std.json.__Reflect ) or std.refl.has_annotation( M, std.json.__ReflectAll ) then
			std.compile_error( "std.json: reflect and reflect_all go on the class " + std.refl.typename( T ) + ", not on its block" )
		endwhen
		when std.json.__is_as_value( T, M ) then
			_ = std.json.__check_as_value( T, M )
		endwhen
		var keys as String[]
		when std.json.__includes_members( T, M ) then
			foreach m in std.refl.all_members( T )
				when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
					when std.refl.has_annotation( m, std.json.name ) then
						keys.append( std.refl.annotation( m, std.json.name ).value )
					else
						keys.append( m.name )
					endwhen
					when std.refl.has_annotation( m, std.json.__Strict ) then
						std.compile_error( "std.json: strict goes on a class or a block, not on the member " + m.name + " of " + std.refl.typename( T ) )
					endwhen
					when std.refl.has_annotation( m, std.json.__AsValue ) then
						std.compile_error( "std.json: as_value goes on a class or a block, not on the member " + m.name + " of " + std.refl.typename( T ) )
					endwhen
					when std.refl.has_annotation( m, std.json.__EnumString ) or std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
						alias E = std.refl.typeof( m )
						_ = std.json.__check_enum_member( T, E, std.refl.has_annotation( m, std.json.__EnumString ), std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) )
					endwhen
					var mappings = 0
					var alternatives = 0
					var options = 0
					var quoting = 0
					var formats = 0
					var zeros = 0
					var for_floats = 0
					foreach a in std.refl.annotations( m )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.use ) then
							alternatives = alternatives + 1
							alias V = std.refl.typeof( m )
							_ = std.json.__check_alternative( V, A.Alternative )
						elsewhen std.json.__is_value_mapping( A ) then
							mappings = mappings + 1
							var same = 0
							foreach b in std.refl.annotations( m )
								alias B = std.refl.typeof( b )
								when B is A then
									same = same + 1
								endwhen
							next
							if same > 1 then
								std.compile_error( "std.json: " + "the member " + m.name + " of " + std.refl.typename( T ) + " has " + std.refl.typename( A ) + " twice" )
							endif
							alias W = std.refl.typeof( m )
							_ = std.json.__check_member_mapping( T, W, A )
							when A is std.json.maps.Intrusive then
								_ = std.json.__check_tag_key( W, a.tag )
							endwhen
							when A is std.json.maps.Tagged then
								when not std.refl.is_variant( W ) then
									std.compile_error( "std.json: tagged is for a variant, and the member " + m.name + " of " + std.refl.typename( T ) + " is not one" )
								endwhen
								keys.append( a.tag )
							endwhen
						endwhen
						when std.json.__is_number_option( A ) then
							options = options + 1
							when A is std.json.__Quoting then
								quoting = quoting + 1
							else
								for_floats = for_floats + 1
							endwhen
							when A is std.json.__Format then
								formats = formats + 1
							endwhen
							when A is std.json.__Zero then
								zeros = zeros + 1
							endwhen
						endwhen
					next
					if options > 0 then
						mappings = mappings + 1
						alias Held = std.refl.typeof( m )
						_ = std.json.__check_options( T, Held, quoting, formats, zeros, for_floats )
					endif
					if mappings > 0 and alternatives > 0 then
						std.compile_error( "std.json: the member " + m.name + " of " + std.refl.typename( T ) + " has both a value mapping and use( of )" )
					endif
				endwhen
			next
		endwhen
		foreach item in std.refl.block_items( M )
			' A construct function has no key
			when not std.refl.has_annotation( item, std.json.__Ignored ) and ( std.refl.is_member_line( item ) or item.name <> "construct" ) then
				when std.refl.has_annotation( item, std.json.name ) then
					keys.append( std.refl.annotation( item, std.json.name ).value )
				else
					keys.append( item.name )
				endwhen
				when std.refl.has_annotation( item, std.json.__Strict ) then
					std.compile_error( "std.json: strict goes on a class or a block, not on " + item.name + " of " + std.refl.typename( T ) )
				endwhen
				when std.refl.has_annotation( item, std.json.__AsValue ) then
					std.compile_error( "std.json: as_value goes on a class or a block, not on " + item.name + " of " + std.refl.typename( T ) )
				endwhen
				when std.refl.has_annotation( item, std.json.__EnumString ) or std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
					when std.refl.is_member_line( item ) then
						alias E = std.refl.typeof( item )
						_ = std.json.__check_enum_member( T, E, std.refl.has_annotation( item, std.json.__EnumString ), std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) )
					else
						alias F = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
						_ = std.json.__check_enum_member( T, F, std.refl.has_annotation( item, std.json.__EnumString ), std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) )
					endwhen
				endwhen
				var mappings = 0
				var alternatives = 0
				var options = 0
				var quoting = 0
				var formats = 0
				var zeros = 0
				var for_floats = 0
				foreach a in std.refl.annotations( item )
					alias A = std.refl.typeof( a )
					when std.json.__is_value_mapping( A ) then
						mappings = mappings + 1
						var same = 0
						foreach b in std.refl.annotations( item )
							alias B = std.refl.typeof( b )
							when B is A then
								same = same + 1
							endwhen
						next
						if same > 1 then
							std.compile_error( "std.json: " + item.name + " of " + std.refl.typename( T ) + " has " + std.refl.typename( A ) + " twice" )
						endif
						when std.refl.is_member_line( item ) then
							alias W = std.refl.typeof( item )
							_ = std.json.__check_member_mapping( T, W, A )
							when A is std.json.maps.Intrusive then
								_ = std.json.__check_tag_key( W, a.tag )
							endwhen
							when A is std.json.maps.Tagged then
								when not std.refl.is_variant( W ) then
									std.compile_error( "std.json: tagged is for a variant, and " + item.name + " of " + std.refl.typename( T ) + " is not one" )
								endwhen
								keys.append( a.tag )
							endwhen
						else
							alias X = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
							_ = std.json.__check_member_mapping( T, X, A )
						endwhen
					endwhen
					when std.refl.is_instantiation_of( A, std.json.use ) then
						alternatives = alternatives + 1
						when std.refl.is_member_line( item ) then
							alias L = std.refl.typeof( item )
							_ = std.json.__check_alternative( L, A.Alternative )
						else
							alias R = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
							_ = std.json.__check_alternative( R, A.Alternative )
						endwhen
					endwhen
					when std.json.__is_number_option( A ) then
						options = options + 1
						when A is std.json.__Quoting then
							quoting = quoting + 1
						else
							for_floats = for_floats + 1
						endwhen
						when A is std.json.__Format then
							formats = formats + 1
						endwhen
						when A is std.json.__Zero then
							zeros = zeros + 1
						endwhen
					endwhen
				next
				if options > 0 then
					mappings = mappings + 1
					when std.refl.is_member_line( item ) then
						alias Held = std.refl.typeof( item )
						_ = std.json.__check_options( T, Held, quoting, formats, zeros, for_floats )
					else
						alias Made = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
						_ = std.json.__check_options( T, Made, quoting, formats, zeros, for_floats )
					endwhen
				endif
				if mappings > 0 and alternatives > 0 then
					std.compile_error( "std.json: " + item.name + " of " + std.refl.typename( T ) + " has both a value mapping and use( of )" )
				endif
			endwhen
		next
		for first = 0 to keys.size( )
			for second = first + 1 to keys.size( )
				if keys[first] = keys[second] then
					std.compile_error( "std.json: " + std.refl.typename( T ) + " has two members with the key \"" + keys[first] + "\"" )
				endif
			next
		next
		return true
	endfunction

	' Whether an array takes more than one index
	function __has_sizes( T as Type const ) as Boolean
		when std.refl.is_valid( std.refl.rank( T ) ) then
			return std.refl.rank( T ) > 1
		else
			return false
		endwhen
	endfunction

	' The keys that tags of variants have in an object of T
	function __tags( T as Type const, M as Type const ) as String[]
		var tags as String[]
		when std.refl.member_line_count( M ) = 0 then
			foreach m in std.refl.all_members( T )
				foreach a in std.refl.annotations( m )
					alias A = std.refl.typeof( a )
					when A is std.json.maps.Tagged then
						tags.append( a.tag )
					endwhen
				next
			next
		endwhen
		foreach item in std.refl.block_items( M )
			foreach a in std.refl.annotations( item )
				alias A = std.refl.typeof( a )
				when A is std.json.maps.Tagged then
					tags.append( a.tag )
				endwhen
			next
		next
		return tags
	endfunction

	' Whether a value of type V consumes at most one token in __TokenIndex
	function __is_single_token( V as Type const ) as Boolean
		when V is Boolean or V is String or __is_integer( V ) or __is_float( V ) then
			return true
		elsewhen std.refl.is_customized( std.Nullable( of V ) ) then
			return __is_single_token( std.Nullable( of V ).Value )
		else
			return false
		endwhen
	endfunction

	class __Item( of N as Int64 const )
	endclass

	' Where the values of an object's members are, while it is read
	class __Object( of N as Int64 const )
		' 1 past where each starts, or 0 until it is found
		var at as Int64[const N + 1]
		' Token index of each found value, for O(1) seek in SimdReader
		var token as Int64[const N + 1]
		' The } has been read
		var done = false
		' Where the object begins
		var start = 0
	endclass

endnamespace

namespace std.json.maps
	' Writes a value as its type says.  Alt is the alternative mapping that a
	' member asked for, and Call the one that the call did, each used for the type
	' it is for, where a member's comes first.  Text is how a member says enums are
	' written
	class __Auto( of Alt, Text, Chosen, Call )
		' The value mapping that a member picked
		var chosen as Chosen

		function write( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when std.json.__applies( T, Chosen ) then
				const one_only = std.json.__check_one_applies( T, Chosen )
				var mapping = std.json.__taken( T, chosen )
				var rest = std.json.__without( T, chosen )
				var values = std.json.maps.__Auto( of Alt, Text, std.refl.typeof( rest ), Call )( )
				values.chosen = rest
				alias Picked = std.refl.typeof( mapping )
				when std.refl.has_member( Picked, "write" ) then
					when std.json.__writes_alone( Picked ) then
						' One that holds its own mappings for what is inside, as
						' std.json.array( std.json.signed ) does
						mapping.write( out, value )
					else
						mapping.write( out, value, values )
					endwhen
				else
					const no_write = std.json.__refuse( "std.json cannot write " + std.refl.typename( T ) + ", as " + std.refl.typename( Picked ) + " has no write" )
				endwhen
			elsewhen not (Alt is std.json.__NoAlternative) then
				when T is std.refl.customized_type( Alt ) then
					__write_block( Alt, out, value )
				else
					__write_as_called( out, value )
				endwhen
			else
				__write_as_called( out, value )
			endwhen
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			when std.json.__applies( T, Chosen ) then
				const one_only = std.json.__check_one_applies( T, Chosen )
				var mapping = std.json.__taken( T, chosen )
				var rest = std.json.__without( T, chosen )
				var values = std.json.maps.__Auto( of Alt, Text, std.refl.typeof( rest ), Call )( )
				values.chosen = rest
				alias Picked = std.refl.typeof( mapping )
				when std.refl.has_member( Picked, "parse" ) then
					when std.json.__reads_alone( Picked ) then
						return mapping.parse( T, reader )
					else
						return mapping.parse( T, reader, values )
					endwhen
				else
					const no_parse = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + ", as " + std.refl.typename( Picked ) + " has no parse" )
				endwhen
			elsewhen not (Alt is std.json.__NoAlternative) then
				when T is std.refl.customized_type( Alt ) then
					return __object( T, Alt, reader )
				else
					return __parse_as_called( T, reader )
				endwhen
			else
				return __parse_as_called( T, reader )
			endwhen
		endfunction

		private function __write_as_called( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when not (Call is std.json.__NoAlternative) then
				when T is std.refl.customized_type( Call ) then
					__write_block( Call, out, value )
				else
					__by_type( out, value )
				endwhen
			else
				__by_type( out, value )
			endwhen
		endfunction

		private function __parse_as_called( of R )( T as Type const, reader as R mutable ) as T
			when not (Call is std.json.__NoAlternative) then
				when T is std.refl.customized_type( Call ) then
					return __object( T, Call, reader )
				else
					return __parse_by_type( T, reader )
				endwhen
			else
				return __parse_by_type( T, reader )
			endwhen
		endfunction

		private function __parse_by_type( of R )( T as Type const, reader as R mutable ) as T
			when std.refl.is_customized( std.json.Mapping( of T ) ) then
				return __object( T, std.json.Mapping( of T ), reader )
			elsewhen T is String then
				return reader.read_string( )
			elsewhen T is Boolean then
				return reader.read_boolean( )
			elsewhen __is_integer( T ) or __is_float( T ) then
				return reader.read_number( T )
			elsewhen std.refl.is_enum( T ) then
				return __parse_enum( T, reader )
			elsewhen T is Byte then
				return reader.read_number( UInt8 ) as Byte
			elsewhen T is Char8 then
				var start = reader.position( )
				var got = 0 as Char8
				var ok = false
				reader.read_text( function( bytes )
					if bytes.size( ) = 1 then
						got = bytes[0] as Char8
						ok = true
					endif
				endfunction )
				if not ok then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.wrong_size, "Expected a string of one code unit" )
				endif
				return got
			elsewhen T is CodePoint then
				var start = reader.position( )
				var got as CodePoint
				var ok = false
				reader.read_text( function( bytes )
					if bytes.size( ) = 1 then
						got = bytes[0] as UInt8 as UInt32 as CodePoint
						ok = true
					endif
				endfunction )
				if ok then
					return got
				endif
				reader.seek( start )
				return __to_code_point( reader, start, reader.read_string( ) )
			elsewhen T is std.Char then
				var start = reader.position( )
				return __to_char( reader, start, reader.read_string( ) )
			elsewhen T is std.Char8View or std.json.__is_view( T ) then
				const only_written = std.json.__refuse( "std.json cannot read a " + std.refl.typename( T ) + ", which has no elements of its own: read into an array or a String" )
			elsewhen std.json.__is_bytes( T ) then
				return __read_base64( T, reader )
			elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
				var point as std.Nullable( of T )
				when R is std.json.SimdReader then
					if std.optimization.inline( reader.__is_null( ) ) then
						reader.read_null( )
						return point.construct_empty( )
					endif
				else
					if reader.kind( ) = std.json.Kind.null then
						reader.read_null( )
						return point.construct_empty( )
					endif
				endwhen
				alias Value = std.Nullable( of T ).Value
				return point.construct_value( parse( Value, reader ) )
			elsewhen std.refl.is_valid( std.refl.rank( T ) ) and std.json.__has_sizes( T ) then
				return __sized( T, reader )
			elsewhen std.refl.is_fixed_array( T ) then
				var result as T
				alias Element = std.refl.elementtype( T )
				when R is std.json.SimdReader and ( __is_integer( Element ) or __is_float( Element ) ) then
					if reader.__read_numbers( result ) then
						return result
					endif
				endwhen
				reader.begin_array( )
				for n = 0 to result.size( )
					if not reader.has_element( ) then
						throw reader.error( std.json.ParseReason.wrong_size, "An array has too few elements for " + std.refl.typename( T ) )
					endif
					result[n] = parse( std.refl.elementtype( T ), reader )
				next
				if reader.has_element( ) then
					throw reader.error( std.json.ParseReason.wrong_size, "An array has too many elements for " + std.refl.typename( T ) )
				endif
				return result
			elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
				var result as T
				alias Element = std.refl.elementtype( T )
				when R is std.json.SimdReader and std.refl.is_fixed_array( Element ) then
					alias Inner = std.refl.elementtype( Element )
					when __is_float( Inner ) then
						if reader.__read_fixed_float_arrays( result ) then
							return result
						endif
					endwhen
				endwhen
				reader.begin_array( )
				while reader.has_element( )
					result.append( parse( Element, reader ) )
				wend
				return result
			elsewhen std.refl.is_instantiation_of( T, std.Tuple ) then
				reader.begin_array( )
				return __read_tuple( T, reader )
			elsewhen std.refl.is_class( T ) then
				return __object( T, std.json.__NoBlock, reader )
			elsewhen std.refl.is_variant( T ) then
				const no_layout = std.json.__refuse( "std.json has no layout for the variant " + std.refl.typename( T ) + ": ask for std.json.untagged, intrusive, wrapped or tagged on the member or a customize block" )
			else
				const no_mapping = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) )
			endwhen
		endfunction

		' start is where the string is, for what is wrong with it
		private unsafe function __to_code_point( of R )( reader as R mutable, start as Int64, readonly text as String ) as CodePoint
			var points = text.code_points( )
			if points.size( ) <> 1 then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.wrong_size, "Expected a string of one code point" )
			endif
			return points[0]
		endfunction

		private function __to_char( of R )( reader as R mutable, start as Int64, readonly text as String ) as std.Char
			if text.size( ) <> 1 then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.wrong_size, "Expected a string of one character" )
			endif
			return std.Char( text )
		endfunction

		private function __read_base64( of R )( T as Type const, reader as R mutable ) as T
			var start = reader.position( )
			var bytes as Byte[]
			if not reader.read_text( function( text )
				return std.json.__base64_decode( text, bytes )
			endfunction ) then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.invalid_base64, "Expected a base64 string" )
			endif
			when std.refl.is_fixed_array( T ) then
				var result as T
				if bytes.size( ) <> result.size( ) then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.wrong_size, "The bytes are the wrong number for " + std.refl.typename( T ) )
				endif
				for n = 0 to result.size( )
					result[n] = bytes[n]
				next
				return result
			else
				return bytes
			endwhen
		endfunction

		' An array with more than one size is arrays of arrays.  The sizes are
		' those of the first array at each depth, and the others have to match
		private function __sized( of R )( T as Type const, reader as R mutable ) as T
			const rank = std.refl.rank( T )
			var sizes = Int64[rank]
			var start = reader.position( )
			__measure( reader, sizes, 0 )
			reader.seek( start )
			var result as T
			when std.refl.is_fixed_array( T ) then
				for d = 0 to rank
					if sizes[d] <> result.size( d ) then
						throw reader.error( std.json.ParseReason.wrong_size, "An array is the wrong size for " + std.refl.typename( T ) )
					endif
				next
			else
				__resize( result, sizes )
			endwhen
			if result.size( ) = 0 then
				__read_empty( reader, sizes, 0 )
				return result
			endif
			' The elements are gone through with the last index changing fastest,
			' which is the order they are written in.  spans[d] is how many are in
			' one array at depth d
			var spans = std.json.maps.__spans( sizes )
			var n = 0
			__open_row( reader )
			alias Item = std.refl.elementtype( T )
			foreach element in result
				for d = 1 to rank
					if n % spans[d] = 0 then
						__next_in_row( reader )
						__open_row( reader )
					endif
				next
				__next_in_row( reader )
				element = parse( Item, reader )
				n += 1
				for d = 1 to rank
					if n % spans[d] = 0 then
						__close_row( reader )
					endif
				next
			next
			__close_row( reader )
			return result
		endfunction

		' resize takes a count for each size, which are gathered one at a time
		private function __resize( array mutable, readonly sizes as Int64[], readonly ...counts )
			when counts.size( ) = std.refl.rank( std.refl.typeof( array ) ) then
				array.resize( ...counts )
			else
				__resize( array, sizes, ...counts, sizes[counts.size( )] )
			endwhen
		endfunction

		' The arrays of one with no elements
		private function __read_empty( of R )( reader as R mutable, readonly sizes as Int64[], depth as Int64 )
			__open_row( reader )
			for _ = 0 to sizes[depth]
				__next_in_row( reader )
				__read_empty( reader, sizes, depth + 1 )
			next
			__close_row( reader )
		endfunction

		private function __measure( of R )( reader as R mutable, sizes as Int64[] mutable, depth as Int64 )
			__open_row( reader )
			var count = 0
			while reader.has_element( )
				if count = 0 and depth + 1 < sizes.size( ) then
					__measure( reader, sizes, depth + 1 )
				else
					reader.skip( )
				endif
				count += 1
			wend
			sizes[depth] = count
		endfunction

		private function __open_row( of R )( reader as R mutable )
			reader.begin_array( )
		endfunction

		private function __next_in_row( of R )( reader as R mutable )
			if not reader.has_element( ) then
				throw reader.error( std.json.ParseReason.wrong_size, "A row has too few elements" )
			endif
		endfunction

		private function __close_row( of R )( reader as R mutable )
			if reader.has_element( ) then
				throw reader.error( std.json.ParseReason.wrong_size, "A row has too many elements" )
			endif
		endfunction

		private function __parse_enum( of R )( T as Type const, reader as R mutable ) as T
			const either = Text is std.json.__EnumStringOrNumber or ( Text is std.json.__AsDeclared and std.refl.has_annotation( T, std.json.__EnumStringOrNumber ) )
			const text = either or Text is std.json.__EnumString or ( Text is std.json.__AsDeclared and std.refl.has_annotation( T, std.json.__EnumString ) )
			var start = reader.position( )
			when text then
				const unique_names = std.json.__check_enum_names( T )
				if not either or reader.kind( ) = std.json.Kind.string then
					var matched = false
						var ascii_only = true
						var got as T
						reader.read_text( function( bytes )
							var bsize = bytes.size( )
							var bfirst = 0u8
							if bsize > 0 then
								bfirst = bytes[0] as UInt8
							endif
							foreach e in std.refl.enumerators( T )
								when std.refl.has_annotation( e, std.json.name ) then
									const expected = std.refl.annotation( e, std.json.name ).value
								else
									const expected = e.name
								endwhen
								const plain = std.json.__is_plain_key( expected )
								when plain then
									const elen = std.json.__ascii.__byte_len( expected )
									when elen > 0 then
										const efirst = std.json.__ascii.__unit( expected )
										if not matched and bsize = elen and bfirst = efirst and std.json.__bytes_match_text( bytes, expected ) then
											got = e.value
											matched = true
										endif
									else
										if not matched and bsize = 0 then
											got = e.value
											matched = true
										endif
									endwhen
								endwhen
							next
							if not matched then
								for n = 0 to bsize
									if ( bytes[n] as UInt8 ) >= 128u8 then
										ascii_only = false
										break
									endif
								next
							endif
						endfunction )
						if matched then
							return got
						endif
						reader.seek( start )
						if ascii_only then
							throw reader.error( std.json.ParseReason.unknown_enumerator, "Not a name in " + std.refl.typename( T ) )
						endif
					var name = reader.read_string( )
					foreach e in std.refl.enumerators( T )
						when std.refl.has_annotation( e, std.json.name ) then
							const expected = std.refl.annotation( e, std.json.name ).value
						else
							const expected = e.name
						endwhen
						if name = expected then
							return e.value
						endif
					next
					reader.seek( start )
					throw reader.error( std.json.ParseReason.unknown_enumerator, "Not a name in " + std.refl.typename( T ) )
				endif
			endwhen
			when not text or either then
				alias U = std.refl.underlying_type( T )
				var found = T.try_from( reader.read_number( U ) )
				if not found.has_value( ) then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.unknown_enumerator, "Not a value of " + std.refl.typename( T ) )
				endif
				return found.value( )
			endwhen
		endfunction

		private function __write_enum( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when not (Text is std.json.__AsDeclared) or std.refl.has_annotation( T, std.json.__EnumString ) or std.refl.has_annotation( T, std.json.__EnumStringOrNumber ) then
				const unique_names = std.json.__check_enum_names( T )
				foreach e in std.refl.enumerators( T )
					if value = e.value then
						when std.refl.has_annotation( e, std.json.name ) then
							const name = std.refl.annotation( e, std.json.name ).value
						else
							const name = e.name
						endwhen
						out.write_string( name )
						return
					endif
				next
			else
				alias U = std.refl.underlying_type( T )
				out.write_number( value as U )
			endwhen
		endfunction

		' An object as a class, as the block M says, or with __NoBlock, from its
		' members.  It is made with the block's construct, or with T( ...members )
		' for a class whose members are all public and that declares no constructor
		private function __object( of R )( T as Type const, M as Type const, reader as R mutable ) as T
			when std.json.__mapping_count( M ) <> 0 then
				return __read_mapped( T, M, reader )
			elsewhen std.json.__is_as_value( T, M ) and std.json.__function_count( M ) <> 0 then
				return __read_single( T, M, reader )
			elsewhen std.refl.is_union( T ) or std.refl.is_variant( T ) then
				const not_a_class = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) )
			elsewhen not std.refl.has_member( M, "construct" ) and ( std.refl.all_member_count( T ) <> std.refl.member_count( T ) or std.json.__constructors( T ) <> 0 ) then
				const needs_construct = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + ", which has private members or a constructor, without a construct in a std.json.Mapping block" )
			elsewhen not std.refl.has_member( M, "construct" ) and std.refl.member_line_count( M ) <> 0 and not std.json.__lines_are_members( T, M ) then
				const wrong_lines = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + ": without a construct, its block's lines must name every member, in the order the class has them" )
			elsewhen not std.refl.has_member( M, "construct" ) and std.json.__ignored_without_default( T, M ) then
				const no_default = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + ": an ignored member needs a std.json.default_value, or a construct in a std.json.Mapping block" )
			else
				const checked = std.json.__check_mapping( T, M )
				const item_count = std.json.__item_count( T, M )
				var state as std.json.__Object( of item_count )
				state.start = reader.position( )
				when std.json.__is_as_value( T, M ) then
					' The value is here, and there is no object to look through
					const item = std.json.__value_item( T, M )
					state.at[item] = state.start + 1
					state.done = true
				else
					reader.begin_object( )
					when R is std.json.SimdReader and 4 * item_count + 8 <= 256 then
						reader.__ensure( 4 * item_count + 8 )
					endwhen
				endwhen
				return __build( T, M, reader, state )
			endwhen
		endfunction

		' A T as the value mapping of the block M reads it.  It is given the
		' mapping for what the T holds
		private function __read_mapped( of R )( T as Type const, M as Type const, reader as R mutable ) as T
			const checked = std.json.__check_mapped( T, M )
			foreach a in std.refl.annotations( M )
				alias A = std.refl.typeof( a )
				when std.json.__is_value_mapping( A ) then
					when std.refl.has_member( A, "parse" ) then
						var mapping = a
						when std.json.__reads_alone( A ) then
							return mapping.parse( T, reader )
						else
							var values = std.json.maps.__Auto( of Alt, Text, Chosen, Call )( )
							values.chosen = chosen
							return mapping.parse( T, reader, values )
						endwhen
					else
						const no_parse = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + ", as " + std.refl.typename( A ) + " has no parse" )
					endwhen
				endwhen
			next
		endfunction

		' A single value T that a function of the block M gives.  construct makes
		' it from a value of the function's type
		private function __read_single( of R )( T as Type const, M as Type const, reader as R mutable ) as T
			const checked = std.json.__check_mapping( T, M )
			when not std.refl.has_member( M, "construct" ) then
				const needs_construct = std.json.__refuse( "std.json cannot read " + std.refl.typename( T ) + " without a construct in its std.json.Mapping block" )
			else
				var block as M
				foreach item in std.refl.block_items( M )
					when not std.refl.has_annotation( item, std.json.__Ignored ) and item.name <> "construct" then
						alias V = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
						when std.refl.has_annotation( item, std.json.__EnumString ) then
							alias Mode = std.json.__EnumString
						elsewhen std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
							alias Mode = std.json.__EnumStringOrNumber
						else
							alias Mode = std.json.__AsDeclared
						endwhen
						when ( std.json.__any_item_option( M ) and std.json.__item_has_option( M, item.name ) ) or ( std.json.__any_item_mapping( M ) and std.json.__item_has_mapping( M, item.name ) ) then
							var list = std.json.__item_mappings( M, item.name )
							var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
							mapped.chosen = list
							return block.construct( mapped.parse( V, reader ) )
						elsewhen std.refl.has_annotation( item, std.json.use ) then
							foreach a in std.refl.annotations( item )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.use ) then
									return block.construct( std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ).parse( V, reader ) )
								endwhen
							next
						elsewhen std.refl.has_annotation( item, std.json.__EnumString ) or std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
							return block.construct( std.json.maps.__Auto( of Alt, Mode, std.json.__NoMapping, Call )( ).parse( V, reader ) )
						else
							return block.construct( std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( ).parse( V, reader ) )
						endwhen
					endwhen
				next
			endwhen
		endfunction

		' Gets the constructor's arguments in order, each as one more of args, and
		' then makes the T
		private function __build( of R, S )( T as Type const, M as Type const, reader as R mutable, state as S mutable, ...args ) as T
			const item = std.json.__argument_item( T, M, args.size( ) )
			when item < 0 then
				' The rest of the object is checked before anything is made
				when R is std.json.SimdReader and not std.refl.has_annotation( T, std.json.__Strict ) and not std.refl.has_annotation( M, std.json.__Strict ) then
					if not state.done then
						reader.__skip_object_tail( )
						state.done = true
					endif
				else
					while __find_member( T, M, reader, state, -1 ) >= 0
					wend
				endwhen
				when std.refl.has_member( M, "construct" ) then
					var block as M
					return block.construct( ...args )
				else
					return T( ...args )
				endwhen
			elsewhen std.refl.member_line_count( M ) <> 0 then
				foreach line in std.refl.member_lines( M )
					when line.index = item then
						alias V = std.refl.typeof( line )
						when std.refl.has_annotation( line, std.json.__Ignored ) then
							foreach a in std.refl.annotations( line )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.__Default ) then
									const fits = std.json.__check_default( V, a.value )
									return __build( T, M, reader, state, ...args, std.json.__as_default( V, a.value ) )
								endwhen
							next
							throw reader.error( std.json.ParseReason.missing_member, "An ignored member of " + std.refl.typename( T ) + " has no default" )
						else
							var stepped = false
							const batched = 4 * std.json.__item_count( T, M ) + 8 <= 256
							when R is std.json.SimdReader then
								when std.refl.has_annotation( line, std.json.name ) then
									const line_key = std.refl.annotation( line, std.json.name ).value
								else
									const line_key = line.name
								endwhen
								const line_plain = std.json.__is_plain_key( line_key )
								when line_plain then
									const line_key_len = std.json.__ascii.__byte_len( line_key )
									if not state.done and state.at[item] = 0 and std.optimization.inline( reader.__step_plain_member( line_key, line_key_len, batched ) ) then
										state.at[item] = reader.position( ) + 1
										stepped = true
									endif
								endwhen
							endwhen
							var present = stepped or __present( T, M, reader, state, item )
							return std.optimization.inline( __build( T, M, reader, state, ...args, std.optimization.inline( __line_value( V, T, M, reader, state, std.json.__Item( of item )( ), present ) ) ) )
						endwhen
					endwhen
				next
			else
				foreach m in std.refl.all_members( T )
					when m.index = item then
						alias V = std.refl.typeof( m )
						when std.refl.has_annotation( m, std.json.__Ignored ) then
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.__Default ) then
									const fits = std.json.__check_default( V, a.value )
									return __build( T, M, reader, state, ...args, std.json.__as_default( V, a.value ) )
								endwhen
							next
							throw reader.error( std.json.ParseReason.missing_member, "An ignored member of " + std.refl.typename( T ) + " has no default" )
						else
							var stepped = false
							const batched = 4 * std.json.__item_count( T, M ) + 8 <= 256
							when R is std.json.SimdReader then
								when std.refl.has_annotation( m, std.json.name ) then
									const m_key = std.refl.annotation( m, std.json.name ).value
								else
									const m_key = m.name
								endwhen
								const m_plain = std.json.__is_plain_key( m_key )
								when m_plain then
									const m_key_len = std.json.__ascii.__byte_len( m_key )
									if not state.done and state.at[item] = 0 and std.optimization.inline( reader.__step_plain_member( m_key, m_key_len, batched ) ) then
										state.at[item] = reader.position( ) + 1
										stepped = true
									endif
								endwhen
							endwhen
							var present = stepped or __present( T, M, reader, state, item )
							return std.optimization.inline( __build( T, M, reader, state, ...args, std.optimization.inline( __field_value( V, T, M, reader, state, std.json.__Item( of item )( ), present ) ) ) )
						endwhen
					endwhen
				next
			endwhen
		endfunction

		private function __line_value( of R, S, Item as Int64 const )( V as Type const, T as Type const, M as Type const, reader as R mutable, state as S mutable, _ as std.json.__Item( of Item ), present as Boolean ) as V
			foreach line in std.refl.member_lines( M )
				when line.index = Item then
					foreach a in std.refl.annotations( line )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.__Default ) then
							if not present then
								const fits = std.json.__check_default( V, a.value )
								return std.json.__as_default( V, a.value )
							endif
						endwhen
					next
					if std.optimization.likely( present ) then
						when ( std.json.__any_item_option( M ) and std.json.__item_has_option( M, line.name ) ) or ( std.json.__any_item_mapping( M ) and std.json.__item_has_mapping( M, line.name ) ) then
							when std.refl.has_annotation( line, std.json.__EnumString ) then
								alias Mode = std.json.__EnumString
							elsewhen std.refl.has_annotation( line, std.json.__EnumStringOrNumber ) then
								alias Mode = std.json.__EnumStringOrNumber
							else
								alias Mode = std.json.__AsDeclared
							endwhen
							var list = std.json.__item_mappings( M, line.name )
							var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
							mapped.chosen = list
							alias Listed = std.refl.typeof( list )
							when std.json.__is_listed( Listed, std.json.maps.Tagged ) then
								const one_only = std.json.__check_one_applies( V, Listed )
								var picked = std.json.__taken( V, list )
								var rest = std.json.__without( V, list )
								var values = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( rest ), Call )( )
								values.chosen = rest
								return __tagged( V, reader, state.start, state.at[Item], picked, values )
							else
								return __value( V, reader, state.at[Item], state.token[Item], mapped )
							endwhen
						elsewhen std.refl.has_annotation( line, std.json.use ) then
							foreach a in std.refl.annotations( line )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.use ) then
									return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								endwhen
							next
						elsewhen std.refl.has_annotation( line, std.json.__EnumString ) then
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__EnumString, std.json.__NoMapping, Call )( ) )
						elsewhen std.refl.has_annotation( line, std.json.__EnumStringOrNumber ) then
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__EnumStringOrNumber, std.json.__NoMapping, Call )( ) )
						else
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
						endwhen
					endif
					return __missing( T, V, reader )
				endwhen
			next
		endfunction

		private function __field_value( of R, S, Item as Int64 const )( V as Type const, T as Type const, M as Type const, reader as R mutable, state as S mutable, _ as std.json.__Item( of Item ), present as Boolean ) as V
			foreach m in std.refl.all_members( T )
				when m.index = Item then
					foreach a in std.refl.annotations( m )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.__Default ) then
							if not present then
								const fits = std.json.__check_default( V, a.value )
								return std.json.__as_default( V, a.value )
							endif
						endwhen
					next
					if std.optimization.likely( present ) then
						when ( std.json.__any_member_option( T ) and std.json.__member_has_option( T, m.name ) ) or ( std.json.__any_member_mapping( T ) and std.json.__member_has_mapping( T, m.name ) ) then
							when std.refl.has_annotation( m, std.json.__EnumString ) then
								alias Mode = std.json.__EnumString
							elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
								alias Mode = std.json.__EnumStringOrNumber
							else
								alias Mode = std.json.__AsDeclared
							endwhen
							var list = std.json.__member_mappings( T, m.name )
							var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
							mapped.chosen = list
							alias Listed = std.refl.typeof( list )
							when std.json.__is_listed( Listed, std.json.maps.Tagged ) then
								const one_only = std.json.__check_one_applies( V, Listed )
								var picked = std.json.__taken( V, list )
								var rest = std.json.__without( V, list )
								var values = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( rest ), Call )( )
								values.chosen = rest
								return __tagged( V, reader, state.start, state.at[Item], picked, values )
							else
								return __value( V, reader, state.at[Item], state.token[Item], mapped )
							endwhen
						elsewhen std.refl.has_annotation( m, std.json.use ) then
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.use ) then
									return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								endwhen
							next
						elsewhen std.refl.has_annotation( m, std.json.__EnumString ) then
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__EnumString, std.json.__NoMapping, Call )( ) )
						elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__EnumStringOrNumber, std.json.__NoMapping, Call )( ) )
						else
							return __value( V, reader, state.at[Item], state.token[Item], std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
						endwhen
					endif
					return __missing( T, V, reader )
				endwhen
			next
		endfunction

		' Whether the object has item number index, going on through it until it
		' is found
		private function __present( of R, S )( T as Type const, M as Type const, reader as R mutable, state as S mutable, index as Int64 ) as Boolean
			return state.at[index] > 0 or __find_member( T, M, reader, state, index ) = index
		endfunction

		' The value that was found at 1 before at, read with mapping.  It is
		' where reading is, unless it was passed over on the way to an earlier one
		private unsafe function __value( of R, A )( V as Type const, reader as R mutable, at as Int64, tok as Int64, mapping as A ) as V
			var here = reader.position( )
			if std.optimization.likely( here = at - 1 ) then
				when R is std.json.SimdReader and not std.json.__is_single_token( V ) then
					var result = mapping.parse( V, reader )
					reader.__ensure( 256 )
					return result
				elsewhen R is std.json.SimdReader and V is Boolean then
					return std.optimization.inline( mapping.parse( V, reader ) )
				else
					return mapping.parse( V, reader )
				endwhen
			endif
			return __value_seek( V, reader, here, at - 1, tok, mapping )
		endfunction

		private cold unsafe function __value_seek( of R, A )( V as Type const, reader as R mutable, here as Int64, target as Int64, tok as Int64, mapping as A ) as V
			when R is std.json.SimdReader then
				var here_tok = reader.__token_position( )
				reader.__seek_hint( target, tok )
				var value = mapping.parse( V, reader )
				reader.__seek_hint( here, here_tok )
				reader.__ensure( 256 )
				return value
			else
				reader.seek( target )
				var value = mapping.parse( V, reader )
				reader.seek( here )
				return value
			endwhen
		endfunction

		' The value of a variant member whose tag is another member of its object,
		' which starts at start
		private function __tagged( of R, C )( V as Type const, reader as R mutable, start as Int64, at as Int64, mapping as std.json.maps.Tagged, values as C ) as V
			var here = reader.position( )
			reader.seek( start )
			var found = std.json.__find_tag( reader, mapping.tag )
			reader.seek( at - 1 )
			var value = mapping.parse_tagged( V, reader, values, found )
			if here <> at - 1 then
				reader.seek( here )
			endif
			return value
		endfunction

		private cold function __missing_error( of R )( T as Type const, reader as R mutable ) as std.json.ParseError
			return reader.error( std.json.ParseReason.missing_member, "An object is without a member of " + std.refl.typename( T ) )
		endfunction

		' The value of a member that the object does not have
		private function __missing( of R )( T as Type const, V as Type const, reader as R mutable ) as V
			when std.refl.is_customized( std.Nullable( of V ) ) then
				var point as std.Nullable( of V )
				return point.construct_empty( )
			else
				throw __missing_error( T, reader )
			endwhen
		endfunction

		' Goes on through the object to the value of item number wanted, and
		' gives wanted.  Other values are passed over, and where the items' are
		' is noted.  -1 when the object ends first
		private function __find_member( of R, S )( T as Type const, M as Type const, reader as R mutable, state as S mutable, wanted as Int64 ) as Int64
			while not state.done
				if not reader.has_member( ) then
					state.done = true
					break
				endif
				var start = reader.position( )
				var index = __member_index( T, M, reader, wanted )
				when std.refl.has_annotation( T, std.json.__Strict ) or std.refl.has_annotation( M, std.json.__Strict ) then
					var is_tag = false
					if index < 0 then
						reader.seek( start )
						var other = reader.read_key( )
						const tags = std.json.__tags( T, M )
						foreach tag in tags
							if tag = other then
								is_tag = true
							endif
						next
					endif
					if index < 0 and not is_tag then
						reader.seek( start )
						var key = reader.read_key( )
						reader.seek( start )
						throw reader.error( std.json.ParseReason.unknown_member, std.refl.typename( T ) + " has no member \"" + key + "\"" )
					endif
				endwhen
				if index >= 0 then
					' The first of a key is the one used, and the rest are passed over
					if state.at[index] = 0 then
						state.at[index] = reader.position( ) + 1
						when R is std.json.SimdReader then
							state.token[index] = reader.__token_position( )
						endwhen
						if index = wanted then
							when R is std.json.SimdReader then
								reader.__ensure( 256 )
							endwhen
							return index
						endif
					endif
				endif
				reader.skip( )
			wend
			return -1
		endfunction

		' Reads a key, and gives which item it is of, or -1.  The one expected is
		' tried first, without making a String.  An ignored member has no key
		private function __member_index( of R )( T as Type const, M as Type const, reader as R mutable, expected as Int64 ) as Int64
			when std.refl.member_line_count( M ) <> 0 then
				when not ( R is std.json.SimdReader ) then
					if expected >= 0 then
						foreach line in std.refl.member_lines( M )
							when not std.refl.has_annotation( line, std.json.__Ignored ) then
								if line.index = expected then
									when std.refl.has_annotation( line, std.json.name ) then
										const expected_key = std.refl.annotation( line, std.json.name ).value
									else
										const expected_key = line.name
									endwhen
									const plain = std.json.__is_plain_key( expected_key )
									when plain then
										if reader.__match_plain_key( expected_key ) then
											return line.index
										endif
									endwhen
								endif
							endwhen
						next
					endif
				endwhen
				when R is std.json.SimdReader then
					var key_start = 0
					var key_size = 0
					if std.optimization.inline( reader.__peek_raw_key( key_start, key_size ) ) then
						var key_first = 0u8
						if key_size > 0 then
							key_first = std.optimization.inline( reader.__key_byte( key_start ) )
						endif
						foreach line in std.refl.member_lines( M )
							when not std.refl.has_annotation( line, std.json.__Ignored ) then
								when std.refl.has_annotation( line, std.json.name ) then
									const name = std.refl.annotation( line, std.json.name ).value
								else
									const name = line.name
								endwhen
								const plain = std.json.__is_plain_key( name )
								when plain then
									const name_len = std.json.__ascii.__byte_len( name )
									when name_len > 0 then
										const name_first = std.json.__ascii.__unit( name )
										if key_size = name_len and key_first = name_first and std.optimization.inline( reader.__raw_key_is( key_start, name_len, name ) ) then
											reader.__consume_raw_key( )
											return line.index
										endif
									else
										if key_size = 0 then
											reader.__consume_raw_key( )
											return line.index
										endif
									endwhen
								endwhen
							endwhen
						next
						if reader.__is_plain_ascii_key( key_start, key_size ) then
							reader.__consume_raw_key( )
							return -1
						endif
					endif
				endwhen
				var key = reader.read_key( )
				foreach line in std.refl.member_lines( M )
					when not std.refl.has_annotation( line, std.json.__Ignored ) then
						when std.refl.has_annotation( line, std.json.name ) then
							const name = std.refl.annotation( line, std.json.name ).value
						else
							const name = line.name
						endwhen
						if key = name then
							return line.index
						endif
					endwhen
				next
			else
				when not ( R is std.json.SimdReader ) then
					if expected >= 0 then
						foreach m in std.refl.all_members( T )
							when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
								if m.index = expected then
									when std.refl.has_annotation( m, std.json.name ) then
										const expected_key = std.refl.annotation( m, std.json.name ).value
									else
										const expected_key = m.name
									endwhen
									const plain = std.json.__is_plain_key( expected_key )
									when plain then
										if reader.__match_plain_key( expected_key ) then
											return m.index
										endif
									endwhen
								endif
							endwhen
						next
					endif
				endwhen
				when R is std.json.SimdReader then
					var key_start = 0
					var key_size = 0
					if std.optimization.inline( reader.__peek_raw_key( key_start, key_size ) ) then
						var key_first = 0u8
						if key_size > 0 then
							key_first = std.optimization.inline( reader.__key_byte( key_start ) )
						endif
						foreach m in std.refl.all_members( T )
							when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
								when std.refl.has_annotation( m, std.json.name ) then
									const name = std.refl.annotation( m, std.json.name ).value
								else
									const name = m.name
								endwhen
								const plain = std.json.__is_plain_key( name )
								when plain then
									const name_len = std.json.__ascii.__byte_len( name )
									when name_len > 0 then
										const name_first = std.json.__ascii.__unit( name )
										if key_size = name_len and key_first = name_first and std.optimization.inline( reader.__raw_key_is( key_start, name_len, name ) ) then
											reader.__consume_raw_key( )
											return m.index
										endif
									else
										if key_size = 0 then
											reader.__consume_raw_key( )
											return m.index
										endif
									endwhen
								endwhen
							endwhen
						next
						if reader.__is_plain_ascii_key( key_start, key_size ) then
							reader.__consume_raw_key( )
							return -1
						endif
					endif
				endwhen
				var key = reader.read_key( )
				foreach m in std.refl.all_members( T )
					when not std.refl.has_annotation( m, std.json.__Ignored ) and ( std.refl.has_annotation( T, std.json.__ReflectAll ) or not std.refl.is_private( m ) ) then
						when std.refl.has_annotation( m, std.json.name ) then
							const name = std.refl.annotation( m, std.json.name ).value
						else
							const name = m.name
						endwhen
						if key = name then
							return m.index
						endif
					endwhen
				next
			endwhen
			return -1
		endfunction

		private function __by_type( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when std.refl.is_customized( std.json.Mapping( of T ) ) then
				__write_block( std.json.Mapping( of T ), out, value )
			elsewhen T is String then
				out.write_string( value )
			elsewhen T is Boolean then
				out.write_boolean( value )
			elsewhen __is_integer( T ) or __is_float( T ) then
				out.write_number( value )
			elsewhen std.refl.is_enum( T ) then
				__write_enum( out, value )
			elsewhen T is Byte then
				out.write_number( value as UInt8 )
			elsewhen T is Char8 then
				__write_char8( out, value )
			elsewhen T is CodePoint then
				__write_code_point( out, value )
			elsewhen T is std.Char then
				out.write_string( String( value.code_units( ) ) )
			elsewhen T is std.Char8View then
				__write_text_view( out, value )
			elsewhen std.json.__is_view( T ) then
				__write_view( out, value )
			elsewhen std.json.__is_bytes( T ) then
				__write_base64( out, value )
			elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
				var held as std.Nullable( of T )
				if held.has_value( value ) then
					write( out, held.get_value( value ) )
				else
					out.write_null( )
				endif
			elsewhen std.refl.is_valid( std.refl.rank( T ) ) and std.json.__has_sizes( T ) then
				__write_sized( out, value )
			elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
				out.open( "[" )
				var first = true
				foreach v in value
					out.separate( first )
					first = false
					write( out, v )
				next
				out.close( "]" )
			elsewhen std.refl.is_instantiation_of( T, std.Tuple ) then
				__write_tuple( out, value )
			elsewhen std.refl.is_class( T ) then
				__class( out, value )
			elsewhen std.refl.is_variant( T ) then
				const no_layout = std.json.__refuse( "std.json has no layout for the variant " + std.refl.typename( T ) + ": ask for std.json.untagged, intrusive, wrapped or tagged on the member or a customize block" )
			else
				const no_mapping = std.json.__refuse( "std.json has no mapping for " + std.refl.typename( T ) )
			endwhen
		endfunction

		' A Char8 is a string of one code unit, which only ASCII is by itself
		private function __write_char8( of O )( out as O mutable, value as Char8 )
			if ( value as UInt8 ) >= 128u8 then
				throw std.json.Error( "A Char8 above 127 is part of a character, and cannot be written by itself" )
			endif
			var units as Char8[]
			units.append( value )
			out.write_string( String( units ) )
		endfunction

		private function __write_code_point( of O )( out as O mutable, value as CodePoint )
			out.write_string( String( std.Char( value ).code_units( ) ) )
		endfunction

		private function __write_text_view( of O )( out as O mutable, readonly value )
			var units as Char8[]
			for n = 0 to value.size( )
				units.append( value[n] )
			next
			out.write_string( String( units ) )
		endfunction

		private function __write_view( of O )( out as O mutable, readonly value )
			alias E = std.refl.typeof( value[0] )
			when E is Byte then
				__write_base64( out, value )
			else
				out.open( "[" )
				var first = true
				for n = 0 to value.size( )
					out.separate( first )
					first = false
					write( out, value[n] )
				next
				out.close( "]" )
			endwhen
		endfunction

		private unsafe function __write_base64( of O )( out as O mutable, readonly value )
			out.write_string( std.json.__base64_encode( value ) )
		endfunction

		' A std.Tuple is an array of its elements, in order
		private function __write_tuple( of O )( out as O mutable, readonly value )
			out.open( "[" )
			var first = true
			foreach m in std.refl.all_members( std.refl.typeof( value ) )
				out.separate( first )
				first = false
				write( out, std.refl.member( value, m ) )
			next
			out.close( "]" )
		endfunction

		' The elements, each as one more of args, and then the tuple
		private function __read_tuple( of R )( T as Type const, reader as R mutable, ...args ) as T
			when args.size( ) = std.refl.all_member_count( T ) then
				if reader.has_element( ) then
					throw reader.error( std.json.ParseReason.wrong_size, "An array has too many elements for " + std.refl.typename( T ) )
				endif
				return T( ...args )
			else
				if not reader.has_element( ) then
					throw reader.error( std.json.ParseReason.wrong_size, "An array has too few elements for " + std.refl.typename( T ) )
				endif
				foreach m in std.refl.all_members( T )
					when m.index = args.size( ) then
						alias V = std.refl.typeof( m )
						return __read_tuple( T, reader, ...args, parse( V, reader ) )
					endwhen
				next
			endwhen
		endfunction

		private function __write_sized( of O )( out as O mutable, readonly value )
			const rank = std.refl.rank( std.refl.typeof( value ) )
			var sizes = Int64[rank]
			for d = 0 to rank
				sizes[d] = value.size( d )
			next
			if value.size( ) = 0 then
				__write_empty( out, sizes, 0 )
				return
			endif
			var spans = std.json.maps.__spans( sizes )
			var n = 0
			out.open( "[" )
			foreach element in value
				for d = 1 to rank
					if n % spans[d] = 0 then
						out.separate( n % spans[d - 1] = 0 )
						out.open( "[" )
					endif
				next
				out.separate( n % spans[rank - 1] = 0 )
				write( out, element )
				n += 1
				for d = 1 to rank
					if n % spans[d] = 0 then
						out.close( "]" )
					endif
				next
			next
			out.close( "]" )
		endfunction

		private function __write_empty( of O )( out as O mutable, readonly sizes as Int64[], depth as Int64 )
			out.open( "[" )
			for n = 0 to sizes[depth]
				out.separate( n = 0 )
				__write_empty( out, sizes, depth + 1 )
			next
			out.close( "]" )
		endfunction

		' A class from its members
		private function __class( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when std.refl.typename( T ) = "std.BigInt" then
				const not_imported = std.json.__refuse( "std.json writes a std.BigInt when the file has: import std.json_bigint" )
			elsewhen std.refl.typename( T ) = "std.calendar.YearMonthDay" or std.refl.has_member( T, "time_since_epoch" ) or ( std.refl.has_member( T, "count" ) and std.refl.has_member( T, "floor" ) ) then
				const no_date = std.json.__refuse( "std.json writes dates, and times of the SystemClock, when the file has: import std.json_date" )
			elsewhen std.refl.all_member_count( T ) <> std.refl.member_count( T ) and not std.refl.has_annotation( T, std.json.__Reflect ) and not std.refl.has_annotation( T, std.json.__ReflectAll ) and std.json.__annotated_members( T ) = 0 then
				const not_opted_in = std.json.__refuse( std.refl.typename( T ) + " has private members, so std.json needs it to opt in: with @std.json.reflect, @std.json.reflect_all or a customize block" )
			endwhen
			const checked = std.json.__check_mapping( T, std.json.__NoBlock )
			const bare = std.json.__is_as_value( T, std.json.__NoBlock )
			var first = true
			__members( std.json.__NoBlock, out, first, value )
			when not bare then
				__end( out, first )
			endwhen
		endfunction

		' The members of a class, which the block M may make a single value
		private function __members( of O )( M as Type const, out as O mutable, first as Boolean mutable, readonly value )
			alias T = std.refl.typeof( value )
			const bare = std.json.__is_as_value( T, M )
			when std.refl.has_annotation( T, std.json.__ReflectAll ) then
				foreach m in std.refl.all_members( T )
					when not std.refl.has_annotation( m, std.json.__Ignored ) then
						when std.refl.has_annotation( m, std.json.name ) then
							const key = std.json.__escaped( std.refl.annotation( m, std.json.name ).value )
						else
							const key = m.name
						endwhen
						const head = std.json.__head( bare, key )
						const rest = ",\"" + key + "\":"
						when std.refl.has_annotation( m, std.json.__EnumString ) then
							var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumString, std.json.__NoMapping, Call )( )
						elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
							var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumStringOrNumber, std.json.__NoMapping, Call )( )
						else
							var chosen = std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( )
						endwhen
						when ( std.json.__any_member_option( T ) and std.json.__member_has_option( T, m.name ) ) or ( std.json.__any_member_mapping( T ) and std.json.__member_has_mapping( T, m.name ) ) then
							when std.refl.has_annotation( m, std.json.__EnumString ) then
								alias Mode = std.json.__EnumString
							elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
								alias Mode = std.json.__EnumStringOrNumber
							else
								alias Mode = std.json.__AsDeclared
							endwhen
							var list = std.json.__member_mappings( T, m.name )
							var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
							mapped.chosen = list
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when A is std.json.maps.Tagged then
									const tag_key = std.json.__escaped( a.tag )
									const tag_head = "{\"" + tag_key + "\":"
									const tag_rest = ",\"" + tag_key + "\":"
									__member( out, first, tag_head, tag_rest, std.json.__tag_of( std.refl.member( value, m ) ), true, std.json.auto )
								endwhen
							next
							__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), mapped )
						else
							var used = false
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.use ) then
									used = true
									__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								endwhen
							next
							if not used then
								__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), chosen )
							endif
						endwhen
					endwhen
				next
			else
				foreach m in std.refl.members( T )
					when not std.refl.has_annotation( m, std.json.__Ignored ) then
						when std.refl.has_annotation( m, std.json.name ) then
							const key = std.json.__escaped( std.refl.annotation( m, std.json.name ).value )
						else
							const key = m.name
						endwhen
						const head = std.json.__head( bare, key )
						const rest = ",\"" + key + "\":"
						when std.refl.has_annotation( m, std.json.__EnumString ) then
							var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumString, std.json.__NoMapping, Call )( )
						elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
							var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumStringOrNumber, std.json.__NoMapping, Call )( )
						else
							var chosen = std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( )
						endwhen
						when ( std.json.__any_member_option( T ) and std.json.__member_has_option( T, m.name ) ) or ( std.json.__any_member_mapping( T ) and std.json.__member_has_mapping( T, m.name ) ) then
							when std.refl.has_annotation( m, std.json.__EnumString ) then
								alias Mode = std.json.__EnumString
							elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
								alias Mode = std.json.__EnumStringOrNumber
							else
								alias Mode = std.json.__AsDeclared
							endwhen
							var list = std.json.__member_mappings( T, m.name )
							var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
							mapped.chosen = list
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when A is std.json.maps.Tagged then
									const tag_key = std.json.__escaped( a.tag )
									const tag_head = "{\"" + tag_key + "\":"
									const tag_rest = ",\"" + tag_key + "\":"
									__member( out, first, tag_head, tag_rest, std.json.__tag_of( std.refl.member( value, m ) ), true, std.json.auto )
								endwhen
							next
							__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), mapped )
						else
							var used = false
							foreach a in std.refl.annotations( m )
								alias A = std.refl.typeof( a )
								when std.refl.is_instantiation_of( A, std.json.use ) then
									used = true
									__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								endwhen
							next
							if not used then
								__member( out, first, head, rest, std.refl.member( value, m ), std.refl.has_annotation( m, std.json.__WriteNull ), chosen )
							endif
						endwhen
					endwhen
				next
			endwhen
		endfunction

		private function __write_block( of O )( M as Type const, out as O mutable, readonly value )
			when std.json.__mapping_count( M ) <> 0 then
				__write_mapped( M, out, value )
			else
				__block( M, out, value )
			endwhen
		endfunction

		private function __write_mapped( of O )( M as Type const, out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			const checked = std.json.__check_mapped( T, M )
			foreach a in std.refl.annotations( M )
				alias A = std.refl.typeof( a )
				when std.json.__is_value_mapping( A ) then
					when std.refl.has_member( A, "write" ) then
						var mapping = a
						when std.json.__writes_alone( A ) then
							mapping.write( out, value )
						else
							var values = std.json.maps.__Auto( of Alt, Text, Chosen, Call )( )
							values.chosen = chosen
							mapping.write( out, value, values )
						endwhen
					else
						const no_write = std.json.__refuse( "std.json cannot write " + std.refl.typename( T ) + ", as " + std.refl.typename( A ) + " has no write" )
					endwhen
				endwhen
			next
		endfunction

		' A class as the block M says, its member lines and functions in the order
		' they are written.  With no member lines, the members come first
		private function __block( of O )( M as Type const, out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			const checked = std.json.__check_mapping( T, M )
			const bare = std.json.__is_as_value( T, M )
			var first = true
			when std.json.__includes_members( T, M ) then
				__members( M, out, first, value )
			endwhen
			var block as M
			foreach item in std.refl.block_items( M )
				' A construct function is for reading
				when not std.refl.has_annotation( item, std.json.__Ignored ) and ( std.refl.is_member_line( item ) or item.name <> "construct" ) then
					when std.refl.has_annotation( item, std.json.name ) then
						const key = std.json.__escaped( std.refl.annotation( item, std.json.name ).value )
					else
						const key = item.name
					endwhen
					const head = std.json.__head( bare, key )
					const rest = ",\"" + key + "\":"
					when std.refl.has_annotation( item, std.json.__EnumString ) then
						var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumString, std.json.__NoMapping, Call )( )
					elsewhen std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
						var chosen = std.json.maps.__Auto( of Alt, std.json.__EnumStringOrNumber, std.json.__NoMapping, Call )( )
					else
						var chosen = std.json.maps.__Auto( of Alt, std.json.__AsDeclared, std.json.__NoMapping, Call )( )
					endwhen
					when ( std.json.__any_item_option( M ) and std.json.__item_has_option( M, item.name ) ) or ( std.json.__any_item_mapping( M ) and std.json.__item_has_mapping( M, item.name ) ) then
						when std.refl.has_annotation( item, std.json.__EnumString ) then
							alias Mode = std.json.__EnumString
						elsewhen std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
							alias Mode = std.json.__EnumStringOrNumber
						else
							alias Mode = std.json.__AsDeclared
						endwhen
						var list = std.json.__item_mappings( M, item.name )
						var mapped = std.json.maps.__Auto( of Alt, Mode, std.refl.typeof( list ), Call )( )
						mapped.chosen = list
						foreach a in std.refl.annotations( item )
							alias A = std.refl.typeof( a )
							when A is std.json.maps.Tagged then
								const tag_key = std.json.__escaped( a.tag )
								const tag_head = "{\"" + tag_key + "\":"
								const tag_rest = ",\"" + tag_key + "\":"
								when std.refl.is_member_line( item ) then
									__member( out, first, tag_head, tag_rest, std.json.__tag_of( std.refl.member( value, item ) ), true, std.json.auto )
								else
									__member( out, first, tag_head, tag_rest, std.json.__tag_of( std.refl.member( block, item )( value ) ), true, std.json.auto )
								endwhen
							endwhen
						next
						when std.refl.is_member_line( item ) then
							__member( out, first, head, rest, std.refl.member( value, item ), std.refl.has_annotation( item, std.json.__WriteNull ), mapped )
						else
							__member( out, first, head, rest, std.refl.member( block, item )( value ), std.refl.has_annotation( item, std.json.__WriteNull ), mapped )
						endwhen
					else
						var used = false
						foreach a in std.refl.annotations( item )
							alias A = std.refl.typeof( a )
							when std.refl.is_instantiation_of( A, std.json.use ) then
								used = true
								' A member line names a member, and a function makes its value
								when std.refl.is_member_line( item ) then
									__member( out, first, head, rest, std.refl.member( value, item ), std.refl.has_annotation( item, std.json.__WriteNull ), std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								else
									__member( out, first, head, rest, std.refl.member( block, item )( value ), std.refl.has_annotation( item, std.json.__WriteNull ), std.json.maps.__Auto( of A.Alternative, std.json.__AsDeclared, std.json.__NoMapping, Call )( ) )
								endwhen
							endwhen
						next
						if not used then
							when std.refl.is_member_line( item ) then
								__member( out, first, head, rest, std.refl.member( value, item ), std.refl.has_annotation( item, std.json.__WriteNull ), chosen )
							else
								__member( out, first, head, rest, std.refl.member( block, item )( value ), std.refl.has_annotation( item, std.json.__WriteNull ), chosen )
							endwhen
						endif
					endwhen
				endwhen
			next
			when not bare then
				__end( out, first )
			endwhen
		endfunction

		' One member of an object, with head for the first and rest after it.
		' An empty nullable one is left out unless it is asked for.  head and rest are
		' CONST so that each is written with its size known, which is much faster.
		' An empty head is for a single value, which has no key and is always
		' written
		private function __member( of O, A )( out as O mutable, first as Boolean mutable, head as String const, rest as String const, readonly value, write_empty as Boolean, mapping as A )
			if head.size( ) = 0 then
				mapping.write( out, value )
				return
			endif
			alias T = std.refl.typeof( value )
			when std.refl.is_customized( std.Nullable( of T ) ) then
				var held as std.Nullable( of T )
				if not write_empty and not held.has_value( value ) then
					return
				endif
			endwhen
			if first then
				out.first_member( head )
				first = false
			else
				out.member( rest )
			endif
			mapping.write( out, value )
		endfunction

		private function __end( of O )( out as O mutable, first as Boolean )
			if first then
				out.open( "{" )
			endif
			out.close( "}" )
		endfunction
	endclass

	' An integer or a float, which can be in quotes, as some programs need for a
	' number that they cannot hold
	' An integer or a float, with the options of a member.  Those that are about
	' floats do nothing for an integer, which a member that holds both can have
	class Number
		var quoted as std.json.__Quoted
		var allow_nan as Boolean
		var allow_infinity as Boolean
		var format as std.json.__FloatFormat
		var digits = -1
		var negative_zero as std.json.__NegativeZero

		function Number( )
		endfunction

		function kind( ) as std.json.Kind
			if quoted = std.json.__Quoted.always then
				return std.json.Kind.string
			endif
			return std.json.Kind.number
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__takes_number_options( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias T = std.refl.typeof( value )
			when not ( __is_integer( T ) or __is_float( T ) ) then
				' The mapping of the type, such as std.BigInt's, with these options
				alias M = std.json.Mapping( of T )
				foreach a in std.refl.annotations( M )
					alias A = std.refl.typeof( a )
					when std.refl.has_member( A, "with_number_options" ) then
						a.with_number_options( self ).write( out, value, values )
					endwhen
				next
			else
			when __is_float( T ) then
				if not ( value = value ) then
					__write_non_finite( out, "NaN", allow_nan )
					return
				endif
				' Only an infinity is as large as this and unchanged by doubling
				if value <> ( 0 as T ) and value + value = value then
					var text = "Infinity"
					if value < ( 0 as T ) then
						text = "-Infinity"
					endif
					__write_non_finite( out, text, allow_infinity )
					return
				endif
			endwhen
			if quoted = std.json.__Quoted.always then
				out.write( "\"" )
				__write_digits( out, value )
				out.write( "\"" )
			else
				__write_digits( out, value )
			endif
			endwhen
		endfunction

		private function __write_non_finite( of O )( out as O mutable, readonly text as String, allowed as Boolean )
			if not allowed then
				throw std.json.Error( "NaN and Infinity cannot be written as JSON unless std.json.NonFinite allows them" )
			endif
			out.write_string( text )
		endfunction

		private function __write_digits( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			when __is_float( T ) then
				if value = ( 0 as T ) and negative_zero <> std.json.__NegativeZero.minus_zero then
					' 0 and -0 are equal, and their texts are not
					var sign = String( value as Float64 )
					if sign.code_units( )[0] = String( "-" ).code_units( )[0] then
						__write_zero( out, value )
						return
					endif
				endif
				__write_formatted( out, value )
			else
				out.write_number( value )
			endwhen
		endfunction

		private function __write_zero( of O )( out as O mutable, readonly value )
			alias T = std.refl.typeof( value )
			if negative_zero = std.json.__NegativeZero.zero then
				__write_formatted( out, 0 as T )
			elseif format = std.json.__FloatFormat.shortest and digits < 0 then
				out.write( "-0.0" )
			else
				' A precision already says what follows the point
				__write_formatted( out, value )
			endif
		endfunction

		private function __write_formatted( of O )( out as O mutable, readonly value )
			if format = std.json.__FloatFormat.shortest and digits < 0 then
				out.write_number( value )
				return
			endif
			var chars_format = std.numeric.CharsFormat.general
			if format = std.json.__FloatFormat.scientific then
				chars_format = std.numeric.CharsFormat.scientific
			elseif format = std.json.__FloatFormat.decimal then
				chars_format = std.numeric.CharsFormat.fixed
			endif
			out.write_number_as( value, chars_format, digits )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			when not ( __is_integer( T ) or __is_float( T ) ) then
				alias M = std.json.Mapping( of T )
				foreach a in std.refl.annotations( M )
					alias A = std.refl.typeof( a )
					when std.refl.has_member( A, "with_number_options" ) then
						return a.with_number_options( self ).parse( T, reader, values )
					endwhen
				next
			else
			var start = reader.position( )
			when __is_float( T ) then
				if ( allow_nan or allow_infinity ) and reader.kind( ) = std.json.Kind.string then
					var text = reader.read_string( )
					if allow_nan and text = "NaN" then
						var zero = 0 as T
						return zero / zero
					endif
					if allow_infinity and ( text = "Infinity" or text = "Inf" ) then
						return ( 1 as T ) / ( 0 as T )
					endif
					if allow_infinity and ( text = "-Infinity" or text = "-Inf" ) then
						return ( -1 as T ) / ( 0 as T )
					endif
					reader.seek( start )
				endif
			endwhen
			if quoted = std.json.__Quoted.never or ( quoted = std.json.__Quoted.maybe and reader.kind( ) <> std.json.Kind.string ) then
				return reader.read_number( T )
			endif
			var result as T
			var failed = false
			var reason = std.json.ParseReason.invalid_number
			var message = "Expected a number in quotes"
			reader.read_text( function( text )
				if not std.json.__is_quoted_number( text ) then
					failed = true
					return
				endif
				var inner = std.json.Reader( text )
				try
					result = inner.read_number( T )
					inner.finish( )
				catch( e as std.json.ParseError )
					' Something after the number, as in 01, makes it not one
					failed = true
					if e.reason <> std.json.ParseReason.unexpected_token then
						reason = e.reason
					endif
					message = e.message
				endtry
			endfunction )
			if failed then
				reader.seek( start )
				throw reader.error( reason, message )
			endif
			return result
			endwhen
		endfunction
	endclass

	' How many elements of an array with these sizes are in one array at each
	' depth
	function __spans( readonly sizes as Int64[] ) as Int64[]
		var spans = Int64[sizes.size( )]
		var span = 1
		for d = sizes.size( ) - 1 to -1 step -1
			span = span * sizes[d]
			spans[d] = span
		next
		return spans
	endfunction

	' The pairs of a std.HashMap or of an array are read into a T by parse, which
	' is given the types of their keys and values
	function __read_associative( of W, R, C )( T as Type const, mapping as W, reader as R mutable, values as C ) as T
		when std.refl.is_instantiation_of( T, std.HashMap ) then
			alias Key = T.Key
			alias Item = T.Value
			return mapping.read( T, Key, Item, reader, values )
		else
			alias E = std.refl.elementtype( T )
			foreach k in std.refl.all_members( E )
				when k.index = 0 then
					foreach v in std.refl.all_members( E )
						when v.index = 1 then
							alias Key = std.refl.typeof( k )
							alias Item = std.refl.typeof( v )
							return mapping.read( T, Key, Item, reader, values )
						endwhen
					next
				endwhen
			next
		endwhen
	endfunction

	' A map takes the last of a key, as assigning does, and an array keeps them
	' all
	function __add_pair( result mutable, readonly key, readonly value )
		when std.refl.is_instantiation_of( std.refl.typeof( result ), std.HashMap ) then
			result[key] = value
		else
			alias E = std.refl.elementtype( std.refl.typeof( result ) )
			result.append( E( key, value ) )
		endwhen
	endfunction

	' Only asks whether there is a float in a type
	class __Floats
		function takes( T as Type const ) as Boolean
			return __is_float( T )
		endfunction
	endclass

	' A value mapping is given the writer or reader, and values, the mapping for
	' what is inside, which keeps what was asked for at the call or on a member
	class Map
		function kind( ) as std.json.Kind
			return std.json.Kind.object
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__is_associative( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			var first = true
			foreach pair in value
				out.begin_key( first )
				first = false
				foreach m in std.refl.all_members( std.refl.typeof( pair ) )
					when m.index = 0 then
						__write_key( out, std.refl.member( pair, m ) )
						out.end_key( )
					else
						values.write( out, std.refl.member( pair, m ) )
					endwhen
				next
			next
			if first then
				out.open( "{" )
			endif
			out.close( "}" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var mapping as std.json.maps.Map
			return std.json.maps.__read_associative( T, mapping, reader, values )
		endfunction

		function read( of R, C )( T as Type const, Key as Type const, Item as Type const, reader as R mutable, values as C ) as T
			var result as T
			reader.begin_object( )
			while reader.has_member( )
				var start = reader.position( )
				var text = reader.read_key( )
				var key = __read_key( Key, reader, start, text )
				std.json.maps.__add_pair( result, key, values.parse( Item, reader ) )
			wend
			return result
		endfunction

		' A key is a string, so a key that is not a String is one in quotes: a
		' number, true or false.  An enum is its enumerator's name, or what
		' std.json.name gives it
		private function __write_key( of O )( out as O mutable, readonly key )
			alias Key = std.refl.typeof( key )
			when Key is String then
				out.write_string( key )
			elsewhen __is_integer( Key ) or __is_float( Key ) then
				out.write( "\"" )
				out.write_number( key )
				out.write( "\"" )
			elsewhen Key is Boolean then
				out.write( "\"" )
				out.write_boolean( key )
				out.write( "\"" )
			elsewhen Key is Char8 then
				if ( key as UInt8 ) >= 128u8 then
					throw std.json.Error( "A Char8 above 127 is part of a character, and cannot be a key" )
				endif
				var units as Char8[]
				units.append( key )
				out.write_string( String( units ) )
			elsewhen Key is CodePoint then
				out.write_string( String( std.Char( key ).code_units( ) ) )
			elsewhen Key is std.Char then
				out.write_string( String( key.code_units( ) ) )
			elsewhen std.refl.is_enum( Key ) then
				const unique_names = std.json.__check_enum_names( Key )
				foreach e in std.refl.enumerators( Key )
					if key = e.value then
						when std.refl.has_annotation( e, std.json.name ) then
							const name = std.refl.annotation( e, std.json.name ).value
						else
							const name = e.name
						endwhen
						out.write_string( name )
						return
					endif
				next
			elsewhen std.refl.is_valid( key as String ) then
				out.write_string( key as String )
			else
				const wrong_key = std.json.__refuse( "std.json cannot write a key of type " + std.refl.typename( Key ) )
			endwhen
		endfunction

		' The key that text is.  start is where it is, for what is wrong with it
		private unsafe function __read_key( of R )( Key as Type const, reader as R mutable, start as Int64, readonly text as String ) as Key
			when Key is String then
				return text
			elsewhen __is_integer( Key ) or __is_float( Key ) then
				return __key_number( Key, reader, start, text )
			elsewhen Key is Boolean then
				if text = "true" or text = "false" then
					return text = "true"
				endif
				reader.seek( start )
				throw reader.error( std.json.ParseReason.unexpected_token, "Expected a key of true or false" )
			elsewhen Key is Char8 then
				var units = text.code_units( )
				if units.size( ) <> 1 then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.wrong_size, "Expected a key of one code unit" )
				endif
				return units[0]
			elsewhen Key is CodePoint then
				var points = text.code_points( )
				if points.size( ) <> 1 then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.wrong_size, "Expected a key of one code point" )
				endif
				return points[0]
			elsewhen Key is std.Char then
				if text.size( ) <> 1 then
					reader.seek( start )
					throw reader.error( std.json.ParseReason.wrong_size, "Expected a key of one character" )
				endif
				return std.Char( text )
			elsewhen std.refl.is_enum( Key ) then
				const unique_names = std.json.__check_enum_names( Key )
				foreach e in std.refl.enumerators( Key )
					when std.refl.has_annotation( e, std.json.name ) then
						const expected = std.refl.annotation( e, std.json.name ).value
					else
						const expected = e.name
					endwhen
					if text = expected then
						return e.value
					endif
				next
				' Its number too, where the enum says that reading takes that
				when std.refl.has_annotation( Key, std.json.__EnumStringOrNumber ) then
					alias U = std.refl.underlying_type( Key )
					if std.json.__is_quoted_number( std.as_bytes( text ) ) then
						var found = Key.try_from( __key_number( U, reader, start, text ) )
						if found.has_value( ) then
							return found.value( )
						endif
					endif
				endwhen
				reader.seek( start )
				throw reader.error( std.json.ParseReason.unknown_enumerator, "Not a key in " + std.refl.typename( Key ) )
			elsewhen std.refl.is_valid( Key( text ) ) then
				return Key( text )
			else
				const wrong_key = std.json.__refuse( "std.json cannot read a key of type " + std.refl.typename( Key ) )
			endwhen
		endfunction

		private function __key_number( of R )( T as Type const, reader as R mutable, start as Int64, readonly text as String ) as T
			if std.json.__is_quoted_number( std.as_bytes( text ) ) then
				var inner = std.json.Reader( std.as_bytes( text ) )
				try
					var result = inner.read_number( T )
					inner.finish( )
					return result
				catch( e as std.json.ParseError )
					reader.seek( start )
					var reason = e.reason
					if reason = std.json.ParseReason.unexpected_token then
						reason = std.json.ParseReason.invalid_number
					endif
					throw reader.error( reason, e.message )
				endtry
			endif
			reader.seek( start )
			throw reader.error( std.json.ParseReason.invalid_number, "Expected a number as a key" )
		endfunction
	endclass

	' A std.HashSet as an array.  An element that is there twice is in it once
	class Set
		function kind( ) as std.json.Kind
			return std.json.Kind.array
		endfunction

		function takes( T as Type const ) as Boolean
			return std.refl.is_instantiation_of( T, std.HashSet )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.open( "[" )
			var first = true
			foreach element in value
				out.separate( first )
				first = false
				values.write( out, element )
			next
			out.close( "]" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			alias Item = T.Key
			var result as T
			reader.begin_array( )
			while reader.has_element( )
				_ = result.insert( values.parse( Item, reader ) )
			wend
			return result
		endfunction
	endclass

	class Entries
		var key_name as String
		var value_name as String

		function Entries( )
			key_name = "key"
			value_name = "value"
		endfunction

		function Entries( readonly key_name as String, readonly value_name as String )
			self.key_name = key_name
			self.value_name = value_name
		endfunction

		operator ()( readonly key_name as String, readonly value_name as String ) as std.json.maps.Entries
			return std.json.maps.Entries( key_name, value_name )
		endoperator

		function kind( ) as std.json.Kind
			return std.json.Kind.array
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__is_associative( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.open( "[" )
			var first = true
			foreach pair in value
				out.separate( first )
				first = false
				foreach m in std.refl.all_members( std.refl.typeof( pair ) )
					out.begin_key( m.index = 0 )
					when m.index = 0 then
						out.write_string( key_name )
					else
						out.write_string( value_name )
					endwhen
					out.end_key( )
					values.write( out, std.refl.member( pair, m ) )
				next
				out.close( "}" )
			next
			out.close( "]" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var mapping = self
			return std.json.maps.__read_associative( T, mapping, reader, values )
		endfunction

		' The key and the value can come in either order, so where they are is
		' found first.  As in a class, the first of each is used, and what else
		' there is is passed over
		function read( of R, C )( T as Type const, Key as Type const, Item as Type const, reader as R mutable, values as C ) as T
			var result as T
			reader.begin_array( )
			while reader.has_element( )
				var start = reader.position( )
				reader.begin_object( )
				var key_at = -1
				var value_at = -1
				while reader.has_member( )
					var text = reader.read_key( )
					if key_at < 0 and text = key_name then
						key_at = reader.position( )
					elseif value_at < 0 and text = value_name then
						value_at = reader.position( )
					endif
					reader.skip( )
				wend
				var finish = reader.position( )
				if key_at < 0 or value_at < 0 then
					var missing = value_name
					if key_at < 0 then
						missing = key_name
					endif
					reader.seek( start )
					throw reader.error( std.json.ParseReason.missing_member, "An entry has no " + missing )
				endif
				reader.seek( key_at )
				var key = values.parse( Key, reader )
				reader.seek( value_at )
				std.json.maps.__add_pair( result, key, values.parse( Item, reader ) )
				reader.seek( finish )
			wend
			return result
		endfunction
	endclass

	class Pairs
		function kind( ) as std.json.Kind
			return std.json.Kind.array
		endfunction

		function takes( T as Type const ) as Boolean
			return std.json.__is_associative( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			out.open( "[" )
			var first = true
			foreach pair in value
				out.separate( first )
				first = false
				out.open( "[" )
				foreach m in std.refl.all_members( std.refl.typeof( pair ) )
					out.separate( m.index = 0 )
					values.write( out, std.refl.member( pair, m ) )
				next
				out.close( "]" )
			next
			out.close( "]" )
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var mapping as std.json.maps.Pairs
			return std.json.maps.__read_associative( T, mapping, reader, values )
		endfunction

		function read( of R, C )( T as Type const, Key as Type const, Item as Type const, reader as R mutable, values as C ) as T
			var result as T
			reader.begin_array( )
			while reader.has_element( )
				reader.begin_array( )
				__need_element( reader )
				var key = values.parse( Key, reader )
				__need_element( reader )
				std.json.maps.__add_pair( result, key, values.parse( Item, reader ) )
				if reader.has_element( ) then
					throw reader.error( std.json.ParseReason.wrong_size, "A pair has a key and a value only" )
				endif
			wend
			return result
		endfunction

		private function __need_element( of R )( reader as R mutable )
			if not reader.has_element( ) then
				throw reader.error( std.json.ParseReason.wrong_size, "A pair needs a key and a value" )
			endif
		endfunction
	endclass
endnamespace

@std.json.set
customize( of T ) std.json.Mapping( of std.HashSet( of T ) )
	alias Values = T
endcustomize

@std.json.map
customize( of K, V ) std.json.Mapping( of std.HashMap( of K, V ) )
	alias Values = V
endcustomize
