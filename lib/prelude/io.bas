' ----------------------------------------------------------------------------
' Input and output
' ----------------------------------------------------------------------------

namespace std
	' Whether a value is an array of Byte.  It converts to a String, but might not
	' be text, and printing it should not end the program
	function __IsBytes( readonly value ) as Boolean
		if std.refl.is_valid( std.refl.rank( std.refl.typeof( value ) ) ) then
			return std.refl.elementtype( std.refl.typeof( value ) ) is Byte
		endif
		return false
	endfunction

	' The text Format and Print give a value: its AS String when it has one,
	' such as a number or a CLASS with OPERATOR AS String, the elements of an
	' array, the two hex digits of a Byte, the public member variables of any other
	' CLASS, and otherwise its type's name
	function __Text( readonly value ) as String
		if std.refl.is_valid( value as String ) and not std.__IsBytes( value ) then
			return value as String
		elseif std.refl.typeof( value ) is Byte then
			const digits = "0123456789abcdef"
			var number = value as UInt8 as Int64
			return ( digits[number / 16] as String ) + digits[number % 16]
		elseif std.refl.is_valid( std.refl.rank( std.refl.typeof( value ) ) ) then
			var text = "{"
			var first = true
			foreach element in value
				if not first then
					text.append( ", " )
				endif
				first = false
				text.append( std.__Text( element ) )
			next
			text.append( "}" )
			return text
		elseif std.refl.is_valid( value.size( ) ) and std.refl.is_valid( value[0] ) and std.refl.is_valid( value[value.size( )] ) then
			' An index that is not a constant, as a std.Tuple's has to be
			' A container: a CLASS with size( ) and OPERATOR []
			var text = "{"
			for n = 0 to value.size( )
				if n > 0 then
					text.append( ", " )
				endif
				text.append( std.__Text( value[n] ) )
			next
			text.append( "}" )
			return text
		elseif std.refl.is_class( std.refl.typeof( value ) ) then
			var text = std.refl.typename( value ) + " {"
			var first = true
			foreach m in std.refl.members( std.refl.typeof( value ) )
				if not first then
					text.append( "," )
				endif
				first = false
				text.append( " " + m.name + " = " + std.__Text( std.refl.member( value, m ) ) )
			next
			text.append( " }" )
			return text
		endif
		return "<" + std.refl.typename( value ) + ">"
	endfunction

	' What a {} of a format says: which argument, and how its text is laid out.
	' align is <, > or ^, or 0 for the default, and kind is x, X, o, b or e, or 0
	class __FormatSpec
		var index = 0
		var fill = " "
		var align = 0 as Char8
		var plus = false
		var alternate = false
		var zero = false
		var width = -1
		var precision = -1
		var kind = 0 as Char8
		' From a % to the end of the {}, for a value's format( ), or ""
		var pattern = ""
		' The {} as written, for errors
		var text = ""
	endclass

	' A format split into the text between its {}s and what each {} says
	class __ParsedFormat
		var pieces as String[]
		var specs as std.__FormatSpec[]
	endclass

	' A unit of units, or 0 past the end
	function __CharAt( readonly units as Char8[], at as Int64 ) as Char8
		if at < 0 or at >= units.size( ) then
			return 0 as Char8
		endif
		return units[at]
	endfunction

	' The digits from at on, as a number, moving at past them.  Gives -1 when
	' there are none
	function __FormatNumber( readonly units as Char8[], at as Int64 mutable ) as Int64
		var result = -1
		while std.__CharAt( units, at ) >= 48 as Char8 and std.__CharAt( units, at ) <= 57 as Char8
			if result < 0 then
				result = 0
			endif
			result = result * 10 + ( units[at] as UInt8 - 48 ) as Int64
			at = at + 1
		wend
		return result
	endfunction

	' Whether a unit is <, > or ^
	function __IsAlign( unit as Char8 ) as Boolean
		return unit = 60 as Char8 or unit = 62 as Char8 or unit = 94 as Char8
	endfunction

	' Splits format into the text between its {}s, of which there is one more
	' than {}s, and what each {} says.  {{ and }} are { and }.  Gives why it is
	' not a format, such as a { that does not end, or "" when it is one
	function __ParseFormat( readonly format as String, pieces as String[] mutable, specs as std.__FormatSpec[] mutable ) as String
		var units = format.code_units( )
		var piece as Char8[]
		var next_index = 0
		var at = 0
		while at < units.size( )
			var unit = units[at]
			if unit = 125 as Char8 then
				if std.__CharAt( units, at + 1 ) <> 125 as Char8 then
					return "a } on its own is written }}"
				endif
				piece.append( unit )
				at = at + 2
				continue
			endif
			if unit <> 123 as Char8 then
				piece.append( unit )
				at = at + 1
				continue
			endif
			if std.__CharAt( units, at + 1 ) = 123 as Char8 then
				piece.append( unit )
				at = at + 2
				continue
			endif
			var start = at
			at = at + 1
			var spec = std.__FormatSpec( )
			spec.index = std.__FormatNumber( units, at )
			if spec.index < 0 then
				spec.index = next_index
				next_index = next_index + 1
			endif
			if std.__CharAt( units, at ) = 58 as Char8 then
				at = at + 1
				' A fill is the one UTF-8 sequence before an alignment
				var lead = std.__CharAt( units, at ) as UInt8
				var length = 1
				if lead >= 240 then
					length = 4
				elseif lead >= 224 then
					length = 3
				elseif lead >= 192 then
					length = 2
				endif
				if lead <> 0 and std.__IsAlign( std.__CharAt( units, at + length ) ) then
					var fill as Char8[]
					for n = 0 to length
						fill.append( units[at + n] )
					next
					spec.fill = String( fill )
					spec.align = units[at + length]
					at = at + length + 1
				elseif std.__IsAlign( std.__CharAt( units, at ) ) then
					spec.align = units[at]
					at = at + 1
				endif
				if std.__CharAt( units, at ) = 43 as Char8 then
					spec.plus = true
					at = at + 1
				endif
				if std.__CharAt( units, at ) = 35 as Char8 then
					spec.alternate = true
					at = at + 1
				endif
				if std.__CharAt( units, at ) = 48 as Char8 then
					spec.zero = true
					at = at + 1
				endif
				spec.width = std.__FormatNumber( units, at )
				if std.__CharAt( units, at ) = 46 as Char8 then
					at = at + 1
					spec.precision = std.__FormatNumber( units, at )
					if spec.precision < 0 then
						return "a . in a spec is followed by the precision"
					endif
				endif
				var kind = std.__CharAt( units, at )
				if kind = 120 as Char8 or kind = 88 as Char8 or kind = 111 as Char8 or kind = 98 as Char8 or kind = 101 as Char8 then
					spec.kind = kind
					at = at + 1
				elseif kind = 37 as Char8 then
					var pattern as Char8[]
					while at < units.size( ) and units[at] <> 125 as Char8
						pattern.append( units[at] )
						at = at + 1
					wend
					spec.pattern = String( pattern )
				endif
			endif
			if at >= units.size( ) then
				return "a { does not end with }"
			endif
			if units[at] <> 125 as Char8 then
				return "the spec of the {} at unit " + ( start + 1 ) as String + " is not one.  Specs are [[fill]align][+][#][0][width][.precision][type] or [[fill]align][width]%pattern, and {{ is a {"
			endif
			at = at + 1
			var shown as Char8[]
			for n = start to at
				shown.append( units[n] )
			next
			spec.text = String( shown )
			pieces.append( String( piece ) )
			piece = Char8[0]
			specs.append( spec )
		wend
		pieces.append( String( piece ) )
		return ""
	endfunction

	' text padded to the spec's width with its fill.  Numbers go to the right
	' unless the spec says otherwise, and anything else to the left
	function __Pad( readonly text as String, readonly spec as std.__FormatSpec, number as Boolean ) as String
		var count = spec.width - text.size( )
		if count <= 0 then
			return text
		endif
		var align = spec.align
		if align = 0 as Char8 and number then
			align = 62 as Char8
		endif
		var before = 0
		if align = 62 as Char8 then
			before = count
		elseif align = 94 as Char8 then
			before = count / 2
		endif
		var result = ""
		for n = 0 to before
			result.append( spec.fill )
		next
		result.append( text )
		for n = before to count
			result.append( spec.fill )
		next
		return result
	endfunction

	' A number's sign, prefix and digits laid out: 0 puts zeros between the sign
	' and the digits, and otherwise it is padded
	function __NumberLayout( negative as Boolean, readonly prefix as String, readonly digits as String, readonly spec as std.__FormatSpec ) as String
		var sign = ""
		if negative then
			sign = "-"
		elseif spec.plus then
			sign = "+"
		endif
		if spec.zero and spec.align = 0 as Char8 then
			var zeros = spec.width - sign.size( ) - prefix.size( ) - digits.size( )
			var result = sign + prefix
			for n = 0 to zeros
				result.append( "0" )
			next
			result.append( digits )
			return result
		endif
		return std.__Pad( sign + prefix + digits, spec, true )
	endfunction

	' An integer's digits in the base the spec's type says: x, X, o or b, or
	' 10.  A precision or the type e is a precondition violation
	function __IntegerText( of U )( readonly magnitude as U, negative as Boolean, readonly spec as std.__FormatSpec ) as String
		if spec.precision >= 0 or spec.kind = 101 as Char8 then
			precondition_violation( "format gives an integer a precision or the type e" )
		endif
		var base = 10 as U
		var prefix = ""
		var letters = 87 as U
		if spec.kind = 120 as Char8 then
			base = 16 as U
			prefix = "0x"
		elseif spec.kind = 88 as Char8 then
			base = 16 as U
			prefix = "0X"
			letters = 55 as U
		elseif spec.kind = 111 as Char8 then
			base = 8 as U
			prefix = "0o"
		elseif spec.kind = 98 as Char8 then
			base = 2 as U
			prefix = "0b"
		endif
		if not spec.alternate then
			prefix = ""
		endif
		var digits as Char8[]
		var rest = magnitude
		repeat
			var digit = rest % base
			if digit < ( 10 as U ) then
				digits.append( ( digit + ( 48 as U ) ) as Char8 )
			else
				digits.append( ( digit + letters ) as Char8 )
			endif
			rest = rest / base
		until rest = ( 0 as U )
		' They came out last first
		var count = digits.size( )
		for n = 0 to count / 2
			swap( digits[n], digits[count - 1 - n] )
		next
		return std.__NumberLayout( negative, prefix, String( digits ), spec )
	endfunction

	function __NumberText( value as Int64, readonly spec as std.__FormatSpec ) as String
		if value < 0 then
			return std.__IntegerText( ( -( value + 1 ) ) as UInt64 + 1, true, spec )
		endif
		return std.__IntegerText( value as UInt64, false, spec )
	endfunction

	function __NumberText( value as UInt64, readonly spec as std.__FormatSpec ) as String
		return std.__IntegerText( value, false, spec )
	endfunction

	function __NumberText( of T )( readonly value as T, readonly spec as std.__FormatSpec ) as String where T is Int128 or T is UInt128
		if value < ( 0 as T ) then
			return std.__IntegerText( ( -( value + ( 1 as T ) ) ) as UInt128 + ( 1 as UInt128 ), true, spec )
		endif
		return std.__IntegerText( value as UInt128, false, spec )
	endfunction

	' A float's text, which is the shortest that reads back unless the spec
	' gives a precision or the type e
	function __FloatLayout( readonly text as String, readonly spec as std.__FormatSpec ) as String
		if spec.kind <> 0 as Char8 and spec.kind <> 101 as Char8 then
			precondition_violation( "format gives a floating point number a type for integers" )
		endif
		var units = text.code_units( )
		if units.size( ) > 0 and units[0] = 45 as Char8 then
			var digits as Char8[]
			for n = 1 to units.size( )
				digits.append( units[n] )
			next
			return std.__NumberLayout( true, "", String( digits ), spec )
		endif
		return std.__NumberLayout( false, "", text, spec )
	endfunction

	unsafe function __PreciseText( value as Float64, readonly spec as std.__FormatSpec ) as String
		var units = Char8[320 + spec.precision]
		var count = __Float64ToCharsPrecise( value, units, units.size( ), spec.precision, spec.kind = 101 as Char8 )
		units.resize( count )
		return String( units )
	endfunction

	unsafe function __PreciseText( value as Float32, readonly spec as std.__FormatSpec ) as String
		var units = Char8[320 + spec.precision]
		var count = __Float32ToCharsPrecise( value, units, units.size( ), spec.precision, spec.kind = 101 as Char8 )
		units.resize( count )
		return String( units )
	endfunction

	function __NumberText( value as Float64, readonly spec as std.__FormatSpec ) as String
		if spec.precision < 0 and spec.kind = 0 as Char8 then
			return std.__FloatLayout( value as String, spec )
		endif
		return std.__FloatLayout( std.__PreciseText( value, spec ), spec )
	endfunction

	function __NumberText( value as Float32, readonly spec as std.__FormatSpec ) as String
		if spec.precision < 0 and spec.kind = 0 as Char8 then
			return std.__FloatLayout( value as String, spec )
		endif
		return std.__FloatLayout( std.__PreciseText( value, spec ), spec )
	endfunction

	' The text of a value laid out as a {} says
	function __Formatted( value, readonly spec as std.__FormatSpec ) as String
		if spec.pattern <> "" then
			if std.refl.is_valid( value.format( spec.pattern ) ) then
				if spec.plus or spec.alternate or spec.zero or spec.precision >= 0 then
					precondition_violation( "format combines a %pattern with +, #, 0 or a precision" )
				endif
				return std.__Pad( value.format( spec.pattern ), spec, false )
			endif
			precondition_violation( "format gives a %pattern to a type that has none" )
		endif
		if std.refl.is_valid( std.__NumberText( value, spec ) ) then
			return std.__NumberText( value, spec )
		endif
		' The rest are for numbers
		if spec.plus or spec.alternate or spec.zero or spec.kind <> 0 as Char8 then
			precondition_violation( "format gives +, #, 0 or a type to something that is not a number" )
		endif
		var text = std.__Text( value )
		if spec.precision >= 0 and text.size( ) > spec.precision then
			' At most precision Chars
			var shorter = ""
			for n = 0 to spec.precision
				shorter.append( text[n] )
			next
			text = shorter
		endif
		return std.__Pad( text, spec, false )
	endfunction

	' The text of a parsed format, with each {} replaced by its argument's
	function __Assemble( readonly known as std.__ParsedFormat, readonly ...args ) as String
		var texts = String[known.specs.size( )]
		var k = 0
		foreach a in args
			for n = 0 to known.specs.size( )
				if known.specs[n].index = k then
					texts[n] = std.__Formatted( a, known.specs[n] )
				endif
			next
			k = k + 1
		next
		var result = known.pieces[0]
		for n = 0 to known.specs.size( )
			if known.specs[n].index >= args.size( ) then
				precondition_violation( "format uses an argument that was not given" )
			endif
			result.append( texts[n] )
			result.append( known.pieces[n + 1] )
		next
		return result
	endfunction

	private function __BytesContain( readonly bytes as View( of Byte[] ), target as UInt8 ) as Boolean
		for n = 0 to bytes.size( )
			if ( bytes[n] as UInt8 ) = target then
				return true
			endif
		next
		return false
	endfunction

	' What is wrong with a pattern of % and a letter each, as for C's strftime, or
	' "".  letters are those that can be used, or "*" for any that a time has.
	' One that is read can have a width, such as %5Y
	function __PatternProblem( readonly pattern as String, readonly letters as String, reading as Boolean ) as String
		var units = std.as_bytes( pattern )
		var shown = std.as_bytes( letters )
		var all_letters = letters = "*"
		var known_text = "aAbBcCdDeFgGhHIjmMnpqQrRStTuUVwWxXyYzZ%"
		if reading then
			known_text = "aAbBcCdDeFgGhHIjmMnprRStTuUVwWxXyYzZ%"
		endif
		var known = std.as_bytes( known_text )
		var at = 0
		while at < units.size( )
			if ( units[at] as UInt8 ) <> 37u8 then
				at = at + 1
				continue
			endif
			var start = at
			at = at + 1
			if reading then
				var width = -1
				while at < units.size( ) and ( units[at] as UInt8 ) >= 48u8 and ( units[at] as UInt8 ) <= 57u8
					if width < 0 then
						width = 0
					endif
					width = width * 10 + ( ( units[at] as UInt8 ) - 48u8 ) as Int64
					at = at + 1
				wend
				if width = 0 then
					return "a width of 0 leaves nothing to read"
				endif
			endif
			var modifier = 0
			if at < units.size( ) then
				modifier = units[at] as UInt8 as Int64
			endif
			if modifier = 69 or modifier = 79 then
				at = at + 1
			endif
			if at >= units.size( ) then
				return "a % is followed by a letter, and %% is a %"
			endif
			var letter = units[at] as UInt8
			at = at + 1
			var allowed = false
			if modifier = 79 then
				var mod_o = "dDeHImMSuUVwWyz"
				allowed = std.__BytesContain( std.as_bytes( mod_o ), letter )
			elseif modifier = 69 then
				var mod_e = "cCxXyYz"
				allowed = std.__BytesContain( std.as_bytes( mod_e ), letter )
			else
				allowed = std.__BytesContain( known, letter )
			endif
			var shows = all_letters or letter = 110u8 or letter = 116u8 or letter = 37u8 or std.__BytesContain( shown, letter )
			if allowed and shows then
				continue
			endif
			if letter >= 128u8 then
				return "a % is followed by a letter, and %% is a %"
			endif
			var part = String( pattern.code_units( ).slice( start, at - start ) )
			if not allowed then
				return part + " is not one of the letters of a pattern"
			endif
			return "it has nothing for " + part + " to show"
		wend
		return ""
	endfunction

	' Whether a type, by its name, is an integer or a float
	function __IsIntegerName( readonly name as String ) as Boolean
		return name = "Int8" or name = "Int16" or name = "Int32" or name = "Int64" or name = "Int128" or name = "UInt8" or name = "UInt16" or name = "UInt32" or name = "UInt64" or name = "UInt128"
	endfunction

	function __IsFloatName( readonly name as String ) as Boolean
		return name = "Float32" or name = "Float64"
	endfunction

	' Parses format, and checks it against its arguments' types, which kinds
	' lists, each followed by ;.  Each mistake is a compile error that names
	' the function called, as this runs while compiling
	function __CheckFormat( readonly name as String, readonly format as String, readonly kinds as String ) as std.__ParsedFormat
		var known as std.__ParsedFormat
		var problem = std.__ParseFormat( format, known.pieces, known.specs )
		' The name of a $"..." is all of it, which says more than its format does
		var interpolated = name.code_units( ).size( ) > 0 and name.code_units( )[0] = 36 as Char8
		var start = "The format \"" + format + "\" of " + name + ": "
		if interpolated then
			start = name + ": "
		endif
		if problem <> "" then
			' A position in the format of a $"..." is not one in what was written
			if interpolated and problem.code_units( ).size( ) > 11 and String( problem.code_units( ).slice( 0, 11 ) ) = "the spec of" then
				problem = "the spec of the {...} number " + ( known.specs.size( ) + 1 ) as String + " is not one.  Specs are [[fill]align][+][#][0][width][.precision][type] or [[fill]align][width]%pattern"
			endif
			std.compile_error( start + problem )
		endif
		var types as String[]
		var type_units as Char8[]
		foreach unit in kinds.code_units( )
			if unit = 59 as Char8 then
				types.append( String( type_units ) )
				type_units = Char8[0]
			else
				type_units.append( unit )
			endif
		next
		foreach spec in known.specs
			if spec.index >= types.size( ) then
				var count = "are only " + types.size( ) as String + " arguments"
				if types.size( ) = 1 then
					count = "is only 1 argument"
				endif
				std.compile_error( start + spec.text + " is argument " + spec.index as String + ", but there " + count )
			endif
			' A type with a format( ) has | and its letters after its name
			var type_name = types[spec.index]
			var letters = ""
			var bar = type_name.code_units( ).find( 124 as Char8 )
			if bar.has_value( ) then
				letters = String( type_name.code_units( ).slice( bar.value( ) + 1 ) )
				type_name = String( type_name.code_units( ).slice( 0, bar.value( ) ) )
			endif
			var integer = std.__IsIntegerName( type_name )
			var floating = std.__IsFloatName( type_name )
			var described = start + spec.text + " is for argument " + spec.index as String + ", whose type is " + type_name + ", but "
			if interpolated then
				described = start + "the {...} number " + ( spec.index + 1 ) as String + " is a " + type_name + ", but "
			endif
			if spec.pattern <> "" then
				if letters = "" then
					std.compile_error( described + "a % pattern is for dates, times and classes with a format( pattern )" )
				endif
				if spec.precision >= 0 then
					std.compile_error( described + "a % pattern has no precision" )
				endif
				if letters <> "?" then
					var wrong = std.__PatternProblem( spec.pattern, letters, false )
					if wrong <> "" then
						std.compile_error( described + wrong )
					endif
				endif
			endif
			if not integer and not floating and ( spec.plus or spec.alternate or spec.zero or spec.kind <> 0 as Char8 ) then
				std.compile_error( described + "+, #, 0 and a type are for numbers" )
			endif
			if integer and ( spec.precision >= 0 or spec.kind = 101 as Char8 ) then
				std.compile_error( described + "an integer has no precision or e" )
			endif
			if floating and spec.kind <> 0 as Char8 and spec.kind <> 101 as Char8 then
				std.compile_error( described + "x, X, o and b are for integers" )
			endif
		next
		return known
	endfunction

	' A format known while compiling, parsed and checked then.  The type name
	' of each argument is added to kinds, then all are checked at once
	function __KnownFormat( of First )( name as String const, format as String const, kinds as String const, first as First, readonly ...rest ) as std.__ParsedFormat
		if std.refl.can_evaluate( kinds ) then
			if std.refl.is_valid( first.format( "" ) ) then
				' The letters of a pattern that the type has something to show for, or
				' ? when its patterns are its own
				if std.refl.is_valid( First.__letters ) then
					const with_letters = kinds + std.refl.typename( first ) + "|" + First.__letters + ";"
					return std.__KnownFormat( name, format, with_letters, ...rest )
				else
					const with_any = kinds + std.refl.typename( first ) + "|?;"
					return std.__KnownFormat( name, format, with_any, ...rest )
				endif
			else
				const more = kinds + std.refl.typename( first ) + ";"
				return std.__KnownFormat( name, format, more, ...rest )
			endif
		endif
		return std.__ParsedFormat( )
	endfunction

	function __KnownFormat( name as String const, format as String const, kinds as String const ) as std.__ParsedFormat
		if std.refl.can_evaluate( kinds ) then
			const known = std.__CheckFormat( name, format, kinds )
			return known
		endif
		return std.__ParsedFormat( )
	endfunction

	' Format, for the function name called.  A format known while compiling is
	' parsed and checked then; any other when the program runs, where a mistake
	' is a precondition violation
	function __Format( name as String const, format as String const, readonly ...args ) as String
		if std.refl.can_evaluate( format ) then
			var known = std.__KnownFormat( name, format, "", ...args )
			return std.__Assemble( known, ...args )
		endif
		var parsed as std.__ParsedFormat
		var problem = std.__ParseFormat( format, parsed.pieces, parsed.specs )
		if problem <> "" then
			precondition_violation( problem )
		endif
		return std.__Assemble( parsed, ...args )
	endfunction

	' format with each {} replaced by the text of the next of args, and each
	' {n} by the text of args[n], laid out as its spec says, e.g. {:>8.2}
	function format( format as String const, readonly ...args ) as String
		return std.__Format( "std.format", format, ...args )
	endfunction

	' The text of each of args, as a {} gives it, with sep between them
	function __Joined( sep as String const, readonly ...args ) as String
		var text = ""
		var first = true
		foreach value in args
			if not first then
				text.append( sep )
			endif
			first = false
			text.append( std.__Text( value ) )
		next
		return text
	endfunction
endnamespace

namespace std.io
	' Writes the text of a value to standard output, as it is, with no new line.
	' It is written directly, not kept in a buffer, so it is not lost if the
	' program ends abruptly
	function print( value )
	    if std.refl.typeof( value ) is String then
	        value.__Write( 1 )
	    else
		    std.__Text( value ).__Write( 1 )
		endif
	endfunction

	' Writes std.format( format, ... ) to standard output
	function print( format as String const, readonly first, readonly ...rest )
		std.__Format( "std.io.print", format, first, ...rest ).__Write( 1 )
	endfunction

	' The same, followed by a new line
	function println( value )
	    if std.refl.typeof( value ) is String then
	        value.__WriteLine( 1 )
	    else
		    std.__Text( value ).__WriteLine( 1 )
		endif
	endfunction

	function println( format as String const, readonly first, readonly ...rest )
		std.__Format( "std.io.println", format, first, ...rest ).__WriteLine( 1 )
	endfunction

	' A new line
	function println( )
		"".__WriteLine( 1 )
	endfunction

	' Writes the texts of args with sep between them.  sep is written as it is;
	' it is not a format
	function dump( sep as String const, readonly ...args )
		std.__Joined( sep, ...args ).__Write( 1 )
	endfunction

	' The same, followed by a new line
	function dumpln( sep as String const, readonly ...args )
		std.__Joined( sep, ...args ).__WriteLine( 1 )
	endfunction

	' Writes text and a new line to standard error, directly, as Print does
	function print_error( readonly text as String )
		text.__WriteLine( 2 )
	endfunction
endnamespace
