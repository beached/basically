' PROVIDES: std.json.Writer, std.json.Output, std.json.PrettyWriter,
' PROVIDES: std.json.PrettyOutput, std.json.BasicWriter, std.json.BasicOutput,
' PROVIDES: std.json.Minified, std.json.Pretty, std.json.Kind, std.json.signed, std.json.string,
' PROVIDES: std.json.boolean, std.json.array, std.json.nullable
' import std.json: writing JSON, and reading values that are not classes
import std.sink
import std.source
import std.nullable

namespace std.json
	' The basic types of JSON
	enum Kind
		null
		boolean
		number
		string
		object
		array
	endenum

	' What writing throws for a value that JSON cannot hold, or for calls that
	' would not make one JSON value
	class Error
		var message as String

		operator as String
			return message
		endoperator
	endclass

	' A style is a type that says what goes between the pieces of JSON.  All are
	' written the same way, and an empty one writes nothing.  A class with these
	' constants is a style of your own
	class Minified
		' What ends a line
		const newline = ""
		' Each level of depth writes indent this many times
		const indent = ""
		const indent_size = 0
		' What follows the : of a member
		const space = ""
	endclass

	' Each member and element is on a line of its own, indented
	class Pretty
		const newline = "\n"
		const indent = " "
		const indent_size = 2
		const space = " "
	endclass

	' Writes the pieces of JSON to a sink, which it owns.  It checks nothing about
	' the order of what it is given.  Mappings write to it, and add their own
	' punctuation: open and close around an array or object, separate before
	' each element, and first_member or member before each member's value
	class BasicOutput( of Out, Style )
		var out as Out
		private var depth = 0
		' Nothing has been written since the last open, so it closes on its line
		private var opened = false
		' The next { is not written, as its object is the one already open
		private var joining = false
		' That has happened, and what comes next needs a , before it
		private var joined = false

		function BasicOutput( )
		endfunction

		function BasicOutput( sink as Out )
			out = sink
		endfunction

		' Each piece as it is: punctuation, or text that is already escaped
		function write( readonly ...pieces )
			foreach piece in pieces
				put( std.as_bytes( piece ) )
			next
		endfunction

		' The [ or { that begins an array or object
		function open( readonly bracket as String )
			if joining then
				joining = false
				joined = true
				return
			endif
			write( bracket )
			depth = depth + 1
			opened = true
		endfunction

		' What goes before each element of an array
		function separate( first as Boolean )
			if not first or joined then
				write( "," )
				joined = false
			endif
			opened = false
			new_line( )
		endfunction

		' The first member of an object, in place of open.  prefix is {"name":, so
		' that with no line breaks it is written at once
		function first_member( readonly prefix as String )
			when Style.newline = "" then
				if joining then
					joining = false
					write( "," )
					write_key( prefix )
					return
				endif
				write( prefix )
				space( )
				depth = depth + 1
				opened = false
			else
				open( "{" )
				separate( true )
				write_key( prefix )
			endwhen
		endfunction

		' The members after it.  prefix is ,"name":
		function member( readonly prefix as String )
			when Style.newline = "" then
				write( prefix )
				space( )
			else
				separate( false )
				write_key( prefix )
			endwhen
		endfunction

		' The key of a member of an object, in place of open for the first.  For
		' keys that are only known when running
		function key( first as Boolean, readonly name as String )
			if first then
				open( "{" )
			endif
			next_key( first, name )
		endfunction

		' A key that the caller writes between these, inside an object that open
		' began or, for the first, has yet to
		function begin_key( first as Boolean )
			if first then
				open( "{" )
			endif
			separate( first )
		endfunction

		function end_key( )
			write( ":" )
			space( )
		endfunction

		' The same inside an object that open began
		function next_key( first as Boolean, readonly name as String )
			separate( first )
			write_string( name )
			write( ":" )
			space( )
		endfunction

		' The ] or } that ends what was opened
		' The object that is written next is the one that is open, so that its
		' members come after those already there
		function join( )
			joining = true
		endfunction

		function close( readonly bracket as String )
			joined = false
			depth = depth - 1
			if not opened then
				new_line( )
			endif
			opened = false
			write( bracket )
		endfunction

		' The "name": of a prefix, without the , or { before it, and a space
		private function write_key( readonly prefix as String )
			var bytes = std.as_bytes( prefix )
			put( bytes.view( 1, bytes.size( ) - 1 ) )
			space( )
		endfunction

		' A constant of the style costs something to read even when it is empty, so
		' those are only read when there is something in them
		private function space( )
			when Style.space <> "" then
				write( Style.space )
			endwhen
		endfunction

		private function new_line( )
			when Style.newline <> "" then
				write( Style.newline )
				for _ = 0 to depth * Style.indent_size
					write( Style.indent )
				next
			endwhen
		endfunction

		function write_null( )
			write( "null" )
		endfunction

		function write_boolean( value as Boolean )
			if value then
				write( "true" )
			else
				write( "false" )
			endif
		endfunction

		' An integer or a float.  NaN and the infinities are not JSON
		function write_number( readonly value )
			var buffer as Byte[const 64]
			var result = std.numeric.to_chars( buffer.mutable_view( ), value )
			if not result.ok( ) then
				throw std.json.Error( "A number is too long to write" )
			endif
			' Every number ends in a digit, and inf and nan do not
			var last = buffer[result.count - 1] as UInt8
			if last < std.json.__ascii.digit_0 or last > std.json.__ascii.digit_9 then
				throw std.json.Error( "NaN and Infinity cannot be written as JSON" )
			endif
			put( buffer.view( 0, result.count ) )
		endfunction

		' A float as to_chars writes it with a format and a precision
		function write_number_as( readonly value, format as std.numeric.CharsFormat, precision as Int64 )
			' The largest Float64 has 309 digits before the point
			var buffer = Byte[400 + std.math.max( precision, 0 )]
			var result = std.numeric.to_chars( buffer.mutable_view( ), value, format, precision )
			if not result.ok( ) then
				throw std.json.Error( "A number is too long to write" )
			endif
			put( buffer.view( 0, result.count ) )
		endfunction

		' The text in quotes, with what JSON requires escaped.  Runs between
		' escapes go to the sink as they are
		function write_string( readonly value as String )
			write( "\"" )
			var bytes = std.as_bytes( value )
			var start = 0
			var n = std.json.__next_special( bytes, 0 )
			while n < bytes.size( )
				put( bytes.view( start, n - start ) )
				escape( bytes[n] as UInt8 )
				start = n + 1
				n = std.json.__next_special( bytes, start )
			wend
			put( bytes.view( start, bytes.size( ) - start ) )
			write( "\"" )
		endfunction

		private function escape( unit as UInt8 )
			switch unit
				case std.json.__ascii.backspace
					write( "\\b" )
				case std.json.__ascii.tab
					write( "\\t" )
				case std.json.__ascii.line_feed
					write( "\\n" )
				case std.json.__ascii.form_feed
					write( "\\f" )
				case std.json.__ascii.carriage_return
					write( "\\r" )
				case std.json.__ascii.quote
					write( "\\\"" )
				case std.json.__ascii.backslash
					write( "\\\\" )
				default
					var digits = "0123456789abcdef"
					var hex = std.as_bytes( digits )
					write( "\\u00" )
					put( hex.view( ( unit / 16 ) as Int64, 1 ) )
					put( hex.view( ( unit % 16 ) as Int64, 1 ) )
			endswitch
		endfunction

		' All that is written is UTF-8: text of a String, runs of one that end
		' beside an ASCII character, and numbers
		private unsafe function put( readonly bytes as View( of Byte[] ) )
			' An empty piece, as a style's can be, is not given to the sink
			if bytes.size( ) > 0 then
				std.Sink( of Out )( ).write_utf8( out, bytes, std.optimization.promise_valid_data )
			endif
		endfunction
	endclass

	' Writes JSON by hand: it adds the commas, keeps track of the arrays and
	' objects that are open, and checks that what is written is one value.  When
	' it ends, it closes what is still open.  A destructor cannot throw, so a sink
	' that fails then stops the program: finalize( ) first to catch it
	class BasicWriter( of Out, Style )
		var output as std.json.BasicOutput( of Out, Style )
		' How many values are in the whole text, and in each array or object that
		' is open
		private var counts as Int64[]
		' Which of those open are objects
		private var objects as Boolean[]
		' A key has been written, and not yet its value
		private var keyed = false
		' A value is being written, and stays so if writing it throws
		private var writing = false
		' Refers to nothing.  A class with a Handle can be moved but not copied,
		' and a copy of a writer would close its JSON a second time
		private var only_one as Handle

		function BasicWriter( sink as Out )
			output = std.json.BasicOutput( of Out, Style )( sink )
			counts.append( 0 )
			objects.append( false )
		endfunction

		unsafe function ~BasicWriter( )
			try
				finalize( )
			catch( _ )
				precondition_violation( "JSON could not be written to the end" )
			endtry
		endfunction

		' Closes everything that is open, and gives a key with no value a null.
		' After a value that could not be written, what is there is left as it is,
		' so that it is not taken to be whole
		function finalize( )
			if writing then
				return
			endif
			if keyed then
				write_null( )
			endif
			while counts.size( ) > 1
				if objects[objects.size( ) - 1] then
					close_object( )
				else
					close_array( )
				endif
			wend
		endfunction

		' Closes everything, and begins another value on the same sink
		function reset( )
			finalize( )
			if counts.size( ) > 0 then
				counts[0] = 0
			endif
			keyed = false
			writing = false
		endfunction

		function open_array( )
			before_value( )
			output.open( "[" )
			counts.append( 0 )
			objects.append( false )
			writing = false
		endfunction

		function close_array( )
			if counts.size( ) < 2 or in_object( ) then
				throw std.json.Error( "close_array without an array" )
			endif
			_ = counts.pop( )
			_ = objects.pop( )
			output.close( "]" )
		endfunction

		function open_object( )
			before_value( )
			output.open( "{" )
			counts.append( 0 )
			objects.append( true )
			writing = false
		endfunction

		function close_object( )
			if counts.size( ) < 2 or not in_object( ) then
				throw std.json.Error( "close_object without an object" )
			endif
			if keyed then
				throw std.json.Error( "close_object after a key with no value" )
			endif
			_ = counts.pop( )
			_ = objects.pop( )
			output.close( "}" )
		endfunction

		' The key of the next member of an object, whose value is written next
		function add_key( readonly name as String )
			check_whole( )
			if not in_object( ) or keyed then
				throw std.json.Error( "add_key is for the next member of an object" )
			endif
			var last = counts.size( ) - 1
			output.next_key( counts[last] = 0, name )
			counts[last] = counts[last] + 1
			keyed = true
		endfunction

		function write_key_value( readonly name as String, readonly value )
			add_key( name )
			write_value( value )
		endfunction

		function write_key_value( readonly name as String, readonly value, readonly first, ...rest )
			add_key( name )
			write_value( value, first, ...rest )
		endfunction

		function write_null( )
			before_value( )
			output.write_null( )
			writing = false
		endfunction

		function write_boolean( value as Boolean )
			before_value( )
			output.write_boolean( value )
			writing = false
		endfunction

		function write_number( readonly value )
			before_value( )
			output.write_number( value )
			writing = false
		endfunction

		function write_string( readonly value as String )
			before_value( )
			output.write_string( value )
			writing = false
		endfunction

		' An enum as the text of its enumerator, whether or not the enum has
		' std.json.enum_string
		function write_enum_string( readonly value )
			alias T = std.refl.typeof( value )
			when std.refl.is_enum( T ) then
				write_value( value, std.json.__enum_text )
			else
				const not_an_enum = std.json.__refuse( "std.json: write_enum_string is given " + std.refl.typename( T ) + ", which is not an enum" )
			endwhen
		endfunction

		' The same text.  It is the writing side of
		' std.json.enum_string_or_number, which differs only in reading
		function write_enum_string_or_number( readonly value )
			write_enum_string( value )
		endfunction

		' The next value, with the mapping worked out from its type
		function write_value( readonly value )
			before_value( )
			std.json.auto.write( output, value )
			writing = false
		endfunction

		' The next value, with mappings and options, as a member's annotations.
		' A mapping has to write one value, which is not checked
		function write_value( readonly value, readonly first, ...rest )
			alias T = std.refl.typeof( value )
			before_value( )
			std.json.__mapped( T, first, ...rest ).write( output, value )
			writing = false
		endfunction

		' Each of values as an element of the array that is open
		function write_array_values( readonly values )
			check_array( )
			foreach value in values
				write_value( value )
			next
		endfunction

		function write_array_values( readonly values, readonly first, ...rest )
			check_array( )
			foreach value in values
				write_value( value, first, ...rest )
			next
		endfunction

		private function in_object( ) as Boolean
			return objects.size( ) > 0 and objects[objects.size( ) - 1]
		endfunction

		private function check_array( )
			if counts.size( ) < 2 or in_object( ) then
				throw std.json.Error( "write_array_values without an array" )
			endif
		endfunction

		private function check_whole( )
			if writing then
				throw std.json.Error( "An earlier value could not be written" )
			endif
		endfunction

		private function before_value( )
			check_whole( )
			var last = counts.size( ) - 1
			if keyed then
				keyed = false
			elseif in_object( ) then
				throw std.json.Error( "A value in an object needs a key" )
			elseif last > 0 then
				output.separate( counts[last] = 0 )
				counts[last] = counts[last] + 1
			elseif counts[last] > 0 then
				throw std.json.Error( "JSON text holds one value" )
			else
				counts[last] = 1
			endif
			writing = true
		endfunction
	endclass
	alias Output( of Out ) = std.json.BasicOutput( of Out, std.json.Minified )
	alias PrettyOutput( of Out ) = std.json.BasicOutput( of Out, std.json.Pretty )
	alias Writer( of Out ) = std.json.BasicWriter( of Out, std.json.Minified )
	alias PrettyWriter( of Out ) = std.json.BasicWriter( of Out, std.json.Pretty )
endnamespace

namespace std.json.maps
	class Signed
		function kind( ) as std.json.Kind
			return std.json.Kind.number
		endfunction

		function write( of O )( out as O mutable, readonly value )
			out.write_number( value )
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			return reader.read_number( T )
		endfunction
	endclass

	class JsonString
		function kind( ) as std.json.Kind
			return std.json.Kind.string
		endfunction

		function write( of O )( out as O mutable, readonly value as String )
			out.write_string( value )
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			return reader.read_string( )
		endfunction
	endclass

	class JsonBoolean
		function kind( ) as std.json.Kind
			return std.json.Kind.boolean
		endfunction

		function write( of O )( out as O mutable, value as Boolean )
			out.write_boolean( value )
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			return reader.read_boolean( )
		endfunction
	endclass

	class Array( of E )
		var element as E

		function Array( )
		endfunction

		function Array( mapping as E )
			element = mapping
		endfunction

		function kind( ) as std.json.Kind
			return std.json.Kind.array
		endfunction

		function write( of O )( out as O mutable, readonly values )
			out.open( "[" )
			var first = true
			foreach v in values
				out.separate( first )
				first = false
				element.write( out, v )
			next
			out.close( "]" )
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			var result as T
			reader.begin_array( )
			when std.refl.is_fixed_array( T ) then
				var count = 0
				while reader.has_element( )
					if count >= result.size( ) then
						throw reader.error( std.json.ParseReason.wrong_size, "An array has too many elements for " + std.refl.typename( T ) )
					endif
					result[count] = element.parse( std.refl.elementtype( T ), reader )
					count = count + 1
				wend
				if count < result.size( ) then
					throw reader.error( std.json.ParseReason.wrong_size, "An array has too few elements for " + std.refl.typename( T ) )
				endif
			else
				while reader.has_element( )
					result.append( element.parse( std.refl.elementtype( T ), reader ) )
				wend
			endwhen
			return result
		endfunction
	endclass

	class Nullable( of V )
		var held as V

		function Nullable( )
		endfunction

		function Nullable( mapping as V )
			held = mapping
		endfunction

		' The kind of the value.  It also takes null
		function kind( ) as std.json.Kind
			return held.kind( )
		endfunction

		function write( of O )( out as O mutable, readonly value )
			alias Point = std.Nullable( of std.refl.typeof( value ) )
			if Point( ).has_value( value ) then
				held.write( out, Point( ).get_value( value ) )
			else
				out.write_null( )
			endif
		endfunction

		function parse( of R )( T as Type const, reader as R mutable ) as T
			var point as std.Nullable( of T )
			if reader.kind( ) = std.json.Kind.null then
				reader.read_null( )
				return point.construct_empty( )
			endif
			alias Value = std.Nullable( of T ).Value
			return point.construct_value( held.parse( Value, reader ) )
		endfunction
	endclass

	class MakeArray
		operator ()( of E )( element as E ) as std.json.maps.Array( of E )
			return std.json.maps.Array( of E )( element )
		endoperator
	endclass

	class MakeNullable
		operator ()( of V )( held as V ) as std.json.maps.Nullable( of V )
			return std.json.maps.Nullable( of V )( held )
		endoperator
	endclass
endnamespace

namespace std.json
	const signed = std.json.maps.Signed( )
	const string = std.json.maps.JsonString( )
	const boolean = std.json.maps.JsonBoolean( )
	const array = std.json.maps.MakeArray( )
	const nullable = std.json.maps.MakeNullable( )
endnamespace
