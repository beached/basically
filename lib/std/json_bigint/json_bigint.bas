' PROVIDES: std.json.bigint, std.json.maps.BigInteger
' std.BigInt as a JSON number with all of its digits, or as a string of them.  It is beside std.json so
' that only the programs that want it compile std.bigint
import std.bigint
import std.json

namespace std.json.maps
	class BigInteger
		var quoted as std.json.__Quoted

		function BigInteger( )
		endfunction

		' With the options that a member has
		function with_number_options( readonly options ) as std.json.maps.BigInteger
			var result as std.json.maps.BigInteger
			result.quoted = options.quoted
			return result
		endfunction

		function kind( ) as std.json.Kind
			if quoted = std.json.__Quoted.always then
				return std.json.Kind.string
			endif
			return std.json.Kind.number
		endfunction

		function takes( T as Type const ) as Boolean
			return T is std.BigInt
		endfunction

		unsafe function write( of O, C )( out as O mutable, readonly value, values as C )
			var digits = value as String
			if quoted = std.json.__Quoted.always then
				out.write_string( digits )
			else
				out.write( digits )
			endif
		endfunction

		unsafe function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			var start = reader.position( )
			if quoted = std.json.__Quoted.never or ( quoted = std.json.__Quoted.maybe and reader.kind( ) <> std.json.Kind.string ) then
				return __read( T, reader, start )
			endif
			var result as T
			var failed = false
			var reason = std.json.ParseReason.invalid_number
			var message = "Expected an integer in quotes"
			reader.read_text( function( text )
				if not std.json.__is_quoted_number( text ) then
					failed = true
					return
				endif
				var inner = std.json.Reader( text )
				try
					result = __read( T, inner, 0 )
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
		endfunction

		' The integer that reader is at, which starts at start
		unsafe function __read( of R )( T as Type const, reader as R mutable, start as Int64 ) as T
			return reader.read_integer_text( function( text )
				var result as T
				var parsed = result.from_chars( text )
				if not parsed.ok( ) then
					throw std.json.ParseError( std.json.ParseReason.number_out_of_range, start, "The number has too many digits for a std.BigInt" )
				endif
				return result
			endfunction )
		endfunction
	endclass
endnamespace

namespace std.json
	' std.BigInt as a number, or with std.json.quoted, as a string
	const bigint = std.json.maps.BigInteger( )
endnamespace

@std.json.bigint
customize std.json.Mapping( of std.BigInt )
	' A number has no values inside it
	alias Values = std.json.__NoValues
endcustomize
