' PROVIDES: std.Binary, std.binary.encode, std.binary.decode, std.binary.Writer, std.binary.Reader, std.binary.Limits, std.binary.DecodeError
' import std.binary: values as bytes, for the program that wrote them to read.
' There is no identity in a value, so the parts are written in order and read
' back the same way.  The bytes are in the machine's own order and say nothing
' about their types, so they are only for the same build
import std.hash_map

namespace std
	' How std.binary treats a class.  Without a block, a class is encoded when it
	' declares no constructor and no destructor, all of its members are public and
	' nothing in it is unsafe.  In a customize std.Binary( of T ):
	'   const allow_private = true  encodes private members too
	'   member lines                are written, and given to a constructor
	'   write and read              replace all of that
	'   nothing                     T cannot be encoded
	customizable class Binary( of T )
		const allow_private = false

		' A const of a point is read through a function, which a block inherits
		function __allows_private( ) as Boolean
			return allow_private
		endfunction
	endclass
endnamespace

namespace std.binary
	' The bytes are not a value of the type asked for, or are over a limit
	class DecodeError
		var text as String

		function DecodeError( readonly text as String )
			self.text = text
		endfunction

		operator as String
			return text
		endoperator
	endclass

	' What decode accepts, as the bytes can come from anywhere
	class Limits
		' All of the bytes
		var max_bytes = 1073741824
		' The length of one array, String or map
		var max_length = 16777216
		' The lengths added together
		var max_items = 16777216
		' How deep values can be inside each other
		var max_depth = 200
	endclass

	class Writer
		private var bytes as Byte[]

		function Writer( )
		endfunction

		' Adds value to the bytes.  A write function in a std.Binary block uses
		' it for each part
		function write( readonly value )
			alias T = std.refl.typeof( value )
			' The writing of a refused type is not compiled, as that has errors
			' of its own that would hide why it was refused
			when std.binary.__can( T, true ) then
				std.binary.__write( self, value )
			else
				const refused = std.binary.__require( T, true )
			endwhen
		endfunction

		function __put( readonly value )
			var view = std.as_bytes( value )
			foreach byte in view
				bytes.append( byte )
			next
		endfunction

		function __finish( ) as Byte[]
			return bytes
		endfunction
	endclass

	class Reader
		private var bytes as Byte[]
		private var limits as std.binary.Limits
		private var at = 0
		private var items = 0
		private var depth = 0

		function Reader( readonly bytes as Byte[], readonly limits as std.binary.Limits )
			if bytes.size( ) > limits.max_bytes then
				throw std.binary.DecodeError( "there are more bytes than the limit" )
			endif
			self.bytes = bytes
			self.limits = limits
		endfunction

		' The next value, which is a T.  A read function in a std.Binary block
		' uses it for each part
		function read( T as Type const ) as T
			when std.binary.__can( T, false ) then
				return std.binary.__read( T, self )
			else
				const refused = std.binary.__require( T, false )
				throw std.binary.DecodeError( "a refused type" )
			endwhen
		endfunction

		function __byte( ) as Byte
			if at >= bytes.size( ) then
				throw std.binary.DecodeError( "the bytes end too soon" )
			endif
			var result = bytes[at]
			at += 1
			return result
		endfunction

		' How many parts something has, which is counted against the limits
		function __length( ) as Int64
			var length = std.binary.__read( Int64, self )
			if length < 0 or length > limits.max_length then
				throw std.binary.DecodeError( "a length is negative or over the limit" )
			endif
			if length > limits.max_items - items then
				throw std.binary.DecodeError( "there are more items than the limit" )
			endif
			items += length
			return length
		endfunction

		function __bytes( count as Int64 ) as Byte[]
			if count > bytes.size( ) - at then
				throw std.binary.DecodeError( "the bytes end too soon" )
			endif
			var result as Byte[]
			result.append_all( bytes.slice( at, count ) )
			at += count
			return result
		endfunction

		function __enter( )
			if depth >= limits.max_depth then
				throw std.binary.DecodeError( "values are inside each other deeper than the limit" )
			endif
			depth += 1
		endfunction

		function __leave( )
			depth -= 1
		endfunction

		function __finish( )
			if at <> bytes.size( ) then
				throw std.binary.DecodeError( "there are bytes after the value" )
			endif
		endfunction
	endclass

	' value as bytes
	function encode( readonly value ) as Byte[]
		var out = std.binary.Writer( )
		out.write( value )
		return out.__finish( )
	endfunction

	' The T that bytes are, all of them.  Throws std.binary.DecodeError
	function decode( T as Type const, readonly bytes as Byte[], readonly limits as std.binary.Limits ) as T
		var from = std.binary.Reader( bytes, limits )
		var result = from.read( T )
		from.__finish( )
		return result
	endfunction

	function decode( T as Type const, readonly bytes as Byte[] ) as T
		var limits as std.binary.Limits
		return std.binary.decode( T, bytes, limits )
	endfunction

	' Whether a T is written as the bytes it is held in
	function __is_raw( T as Type const ) as Boolean
		return T is Boolean or T is Char8 or T is Byte or T is CodePoint or __is_integer( T ) or __is_float( T )
	endfunction

	' Whether the block B has its own function of that name
	function __has_function( B as Type const, readonly name as String ) as Boolean
		foreach f in std.refl.block_items( B, std.refl.Items.functions )
			if f.name = name then
				return true
			endif
		next
		return false
	endfunction

	function __can( T as Type const, writing as Boolean ) as Boolean
		var seen as String[]
		return std.binary.__problem( T, writing, seen ) = ""
	endfunction

	' Stops compiling when a T cannot be written, or read, and says why
	function __require( T as Type const, writing as Boolean ) as Boolean
		var seen as String[]
		var why = std.binary.__problem( T, writing, seen )
		if why <> "" then
			var verb = "decoded"
			if writing then
				verb = "encoded"
			endif
			std.compile_error( "std.binary: " + std.refl.typename( T ) + " cannot be " + verb + ": " + why )
		endif
		return true
	endfunction

	' Why a T cannot be, or "".  seen has the names of the classes and variants
	' already looked in, as one can hold itself
	function __problem( T as Type const, writing as Boolean, seen as String[] mutable ) as String
		when std.binary.__is_raw( T ) or T is String then
			return ""
		elsewhen T is Handle then
			return "a Handle refers to something that only this program has"
		elsewhen std.refl.is_enum( T ) then
			return ""
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			when std.refl.rank( T ) > 1 then
				return "arrays of more than one dimension are not supported yet"
			else
				alias E = std.refl.elementtype( T )
				return std.binary.__problem( E, writing, seen )
			endwhen
		else
			var name = std.refl.typename( T )
			foreach other in seen
				if other = name then
					return ""
				endif
			next
			seen.append( name )
			when std.refl.is_instantiation_of( T, std.Optional ) or std.refl.is_instantiation_of( T, std.Box ) then
				alias V = T.Value
				return std.binary.__problem( V, writing, seen )
			elsewhen std.refl.is_customized( std.Binary( of T ) ) then
				alias B = std.Binary( of T )
				when std.refl.member_line_count( B ) > 0 then
					foreach line in std.refl.member_lines( B )
						alias V = std.refl.typeof( std.refl.member( std.refl.value( T ), line ) )
						var why = std.binary.__problem( V, writing, seen )
						if why <> "" then
							return "its member " + line.name + ": " + why
						endif
					next
					return ""
				else
					var wanted = "read"
					var other = "write"
					if writing then
						wanted = "write"
						other = "read"
					endif
					if std.binary.__has_function( B, wanted ) then
						return ""
					endif
					when std.Binary( of T )( ).__allows_private( ) then
						return std.binary.__problem_class( T, true, writing, seen )
					else
						if std.binary.__has_function( B, other ) then
							return "the customize std.Binary( of " + name + " ) block has no " + wanted
						endif
						return "the customize std.Binary( of " + name + " ) block is empty, which says not to"
					endwhen
				endwhen
			elsewhen std.refl.is_instantiation_of( T, std.Function ) then
				return "a std.Function holds code of this program"
			elsewhen std.refl.is_variant( T ) then
				foreach alt in std.refl.alternatives( T )
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						var why = std.binary.__problem( P, writing, seen )
						if why <> "" then
							return "its alternative " + alt.name + ": " + why
						endif
					endwhen
				next
				return ""
			elsewhen std.refl.is_union( T ) then
				return "a layout union does not say which member it holds"
			elsewhen std.refl.is_class( T ) then
				return std.binary.__problem_class( T, false, writing, seen )
			else
				return "there is no way to write one"
			endwhen
		endwhen
	endfunction

	' Why a class with constructors cannot be handled, or "".  One that takes no
	' arguments makes the object that the members are put in, and the invariant
	' says what they have to be.  Only a class with a Handle, which is refused
	' for that, can have a copy constructor
	function __constructor_problem( T as Type const ) as String
		var count = 0
		var makes = false
		foreach c in std.refl.all_constructors( T )
			_ = c.name
			count += 1
			var needed = 0
			foreach p in std.refl.parameters( c )
				when not std.refl.has_default( p ) then
					needed += 1
				endwhen
			next
			if needed = 0 and not std.refl.is_private( c ) then
				makes = true
			endif
		next
		if count = 0 then
			return ""
		endif
		var what = std.refl.typename( T ) + " declares a constructor"
		var instead = ", so its customize std.Binary block has to list the members to give one, or have a write and read"
		when not std.refl.has_invariant( T ) then
			return what + " and has no invariant" + instead
		else
			if not makes then
				return what + " but none that takes no arguments" + instead
			endif
			return ""
		endwhen
	endfunction

	function __problem_class( T as Type const, private_allowed as Boolean, writing as Boolean, seen as String[] mutable ) as String
		' Nothing below is compiled for one, which may have no constructor that
		' takes no arguments
		when std.binary.__constructor_problem( T ) <> "" then
			return std.binary.__constructor_problem( T )
		else
			if not private_allowed and std.refl.all_member_count( T ) > std.refl.member_count( T ) then
				return std.refl.typename( T ) + " has private members, which const allow_private = true in its customize std.Binary block allows"
			endif
			foreach m in std.refl.all_members( T )
				alias V = std.refl.typeof( m )
				var why = std.binary.__problem( V, writing, seen )
				if why <> "" then
					return "its member " + m.name + ": " + why
				endif
			next
			' A class with a destructor cannot be made while compiling
			when not std.refl.can_evaluate( T( ) ) then
				return std.refl.typename( T ) + " has a destructor, or cannot be made while compiling"
			else
				return ""
			endwhen
		endwhen
	endfunction

	' A number for what a T is made of, which is the same in every program that
	' declares it the same way.  Bytes made for another number are not a T
	unsafe function __TypeId( T as Type const ) as UInt64
		when std.binary.__can( T, false ) then
			var seen as String[]
			return std.hash( std.binary.__Shape( T, seen ) )
		else
			const refused = std.binary.__require( T, false )
			return 0u
		endwhen
	endfunction

	' The names and types of all that a T holds
	function __Shape( T as Type const, seen as String[] mutable ) as String
		var name = std.refl.typename( T )
		when std.binary.__is_raw( T ) or T is String then
			return name
		elsewhen std.refl.is_enum( T ) then
			var shape = name + "{"
			foreach e in std.refl.enumerators( T )
				shape.append( e.name + "," )
			next
			return shape + "}"
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			alias E = std.refl.elementtype( T )
			return name + "(" + std.binary.__Shape( E, seen ) + ")"
		else
			foreach other in seen
				if other = name then
					return name
				endif
			next
			seen.append( name )
			when std.refl.is_instantiation_of( T, std.Optional ) or std.refl.is_instantiation_of( T, std.Box ) or std.refl.is_instantiation_of( T, std.HashSet ) then
				alias V = T.Value
				return name + "(" + std.binary.__Shape( V, seen ) + ")"
			elsewhen std.refl.is_instantiation_of( T, std.HashMap ) then
				alias K = T.Key
				alias V = T.Value
				var key = std.binary.__Shape( K, seen )
				return name + "(" + key + "," + std.binary.__Shape( V, seen ) + ")"
			elsewhen std.refl.is_customized( std.Binary( of T ) ) then
				alias B = std.Binary( of T )
				when std.refl.member_line_count( B ) > 0 then
					var shape = name + "("
					foreach line in std.refl.member_lines( B )
						alias V = std.refl.typeof( std.refl.member( std.refl.value( T ), line ) )
						shape.append( line.name + ":" + std.binary.__Shape( V, seen ) + "," )
					next
					return shape + ")"
				elsewhen std.binary.__has_function( B, "write" ) or std.binary.__has_function( B, "read" ) then
					' What its functions write is not known from the type
					return "custom " + name
				else
					return std.binary.__ShapeOfMembers( T, seen )
				endwhen
			elsewhen std.refl.is_variant( T ) then
				var shape = name + "|"
				foreach alt in std.refl.alternatives( T )
					shape.append( alt.name )
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						shape.append( ":" + std.binary.__Shape( P, seen ) )
					endwhen
					shape.append( "," )
				next
				return shape
			else
				return std.binary.__ShapeOfMembers( T, seen )
			endwhen
		endwhen
	endfunction

	function __ShapeOfMembers( T as Type const, seen as String[] mutable ) as String
		var shape = std.refl.typename( T ) + "{"
		foreach m in std.refl.all_members( T )
			alias V = std.refl.typeof( m )
			shape.append( m.name + ":" + std.binary.__Shape( V, seen ) + "," )
		next
		return shape + "}"
	endfunction

	function __write( out as std.binary.Writer mutable, readonly value )
		alias T = std.refl.typeof( value )
		when std.binary.__is_raw( T ) then
			out.__put( value )
		elsewhen T is String then
			var length = std.as_bytes( value ).size( )
			out.__put( length )
			out.__put( value )
		elsewhen std.refl.is_enum( T ) then
			foreach e in std.refl.enumerators( T )
				if value = e.value then
					var index = e.index
					out.__put( index )
				endif
			next
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			when not std.refl.is_fixed_array( T ) then
				var length = value.size( )
				out.__put( length )
			endwhen
			foreach element in value
				std.binary.__write( out, element )
			next
		elsewhen std.refl.is_instantiation_of( T, std.Optional ) or std.refl.is_instantiation_of( T, std.Box ) then
			var full = value.has_value( )
			out.__put( full )
			if full then
				var held = value.value( )
				std.binary.__write( out, held )
			endif
		elsewhen std.refl.is_customized( std.Binary( of T ) ) then
			alias B = std.Binary( of T )
			when std.refl.member_line_count( B ) > 0 then
				foreach line in std.refl.member_lines( B )
					std.binary.__write( out, std.refl.member( value, line ) )
				next
			elsewhen std.binary.__has_function( B, "write" ) then
				var block as std.Binary( of T )
				block.write( out, value )
			else
				std.binary.__write_members( out, value )
			endwhen
		elsewhen std.refl.is_variant( T ) then
			foreach alt in std.refl.alternatives( T )
				if std.refl.is_alternative( value, alt ) then
					var index = alt.index
					out.__put( index )
					when std.refl.has_payload( alt ) then
						std.binary.__write( out, std.refl.payload( value, alt ) )
					endwhen
				endif
			next
		else
			std.binary.__write_members( out, value )
		endwhen
	endfunction

	function __write_members( out as std.binary.Writer mutable, readonly value )
		alias T = std.refl.typeof( value )
		foreach m in std.refl.all_members( T )
			std.binary.__write( out, std.refl.member( value, m ) )
		next
	endfunction

	function __read( T as Type const, from as std.binary.Reader mutable ) as T
		when T is Boolean then
			var byte = from.__byte( ) as UInt8
			if byte > 1u8 then
				throw std.binary.DecodeError( "a Boolean is neither true nor false" )
			endif
			return byte = 1u8
		elsewhen T is CodePoint then
			var number = std.binary.__read( UInt32, from )
			if number > 1114111u32 or ( number >= 55296u32 and number <= 57343u32 ) then
				throw std.binary.DecodeError( "a number is not a CodePoint" )
			endif
			return number as CodePoint
		elsewhen std.binary.__is_raw( T ) then
			var raw as Byte[const std.refl.sizeof( T )]
			var i = 0
			while i < raw.size( )
				raw[i] = from.__byte( )
				i += 1
			wend
			return std.bit_cast( T, raw )
		elsewhen T is String then
			var data = from.__bytes( from.__length( ) )
			var text = std.try_decode_utf8( data )
			if not text.has_value( ) then
				throw std.binary.DecodeError( "a String is not UTF-8" )
			endif
			return text.value( )
		elsewhen std.refl.is_enum( T ) then
			var index = std.binary.__read( Int64, from )
			foreach e in std.refl.enumerators( T )
				if index = e.index then
					return e.value
				endif
			next
			throw std.binary.DecodeError( "a number is not a value of " + std.refl.typename( T ) )
		else
			from.__enter( )
			var result = std.binary.__read_parts( T, from )
			from.__leave( )
			return result
		endwhen
	endfunction

	' A value made of other values
	function __read_parts( T as Type const, from as std.binary.Reader mutable ) as T
		when std.refl.is_valid( std.refl.rank( T ) ) then
			alias E = std.refl.elementtype( T )
			var result as T
			when std.refl.is_fixed_array( T ) then
				var i = 0
				while i < result.size( )
					result[i] = std.binary.__read( E, from )
					i += 1
				wend
			else
				var length = from.__length( )
				var i = 0
				while i < length
					result.append( std.binary.__read( E, from ) )
					i += 1
				wend
			endwhen
			return result
		elsewhen std.refl.is_instantiation_of( T, std.Optional ) or std.refl.is_instantiation_of( T, std.Box ) then
			alias V = T.Value
			if std.binary.__read( Boolean, from ) then
				return T( std.binary.__read( V, from ) )
			endif
			return T( )
		elsewhen std.refl.is_customized( std.Binary( of T ) ) then
			alias B = std.Binary( of T )
			when std.refl.member_line_count( B ) > 0 then
				return std.binary.__read_lines( T, from )
			elsewhen std.binary.__has_function( B, "read" ) then
				var block as std.Binary( of T )
				return block.read( from )
			else
				return std.binary.__read_members( T, from )
			endwhen
		elsewhen std.refl.is_variant( T ) then
			var index = std.binary.__read( Int64, from )
			foreach alt in std.refl.alternatives( T )
				if index = alt.index then
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						return std.refl.make_alternative( T, alt, std.binary.__read( P, from ) )
					else
						return std.refl.make_alternative( T, alt )
					endwhen
				endif
			next
			throw std.binary.DecodeError( "a number is not an alternative of " + std.refl.typename( T ) )
		else
			return std.binary.__read_members( T, from )
		endwhen
	endfunction

	' A class filled in member by member, whose invariant then has to hold
	function __read_members( T as Type const, from as std.binary.Reader mutable ) as T
		var result as T
		foreach m in std.refl.all_members( T )
			alias V = std.refl.typeof( m )
			std.refl.member( result, m ) = std.binary.__read( V, from )
		next
		var failure = std.refl.check_class_invariants( result )
		if failure.has_value( ) then
			var why = failure.value( )
			throw std.binary.DecodeError( "the invariant of " + std.refl.typename( T ) + " does not hold: " + why.message.value_or( why.check ) )
		endif
		return result
	endfunction

	' A class whose member lines are the arguments of its constructor.  values
	' has those read so far
	function __read_lines( T as Type const, from as std.binary.Reader mutable, readonly ...values ) as T
		when values.size( ) = std.refl.member_line_count( std.Binary( of T ) ) then
			return T( ...values )
		else
			foreach line in std.refl.member_lines( std.Binary( of T ) )
				when line.index = values.size( ) then
					alias V = std.refl.typeof( std.refl.member( std.refl.value( T ), line ) )
					return std.binary.__read_lines( T, from, ...values, std.binary.__read( V, from ) )
				endwhen
			next
		endwhen
	endfunction
endnamespace

customize( of K, V ) std.Binary( of std.HashMap( of K, V ) )
	function write( out as std.binary.Writer mutable, readonly map as std.HashMap( of K, V ) )
		var length = map.size( )
		out.write( length )
		foreach entry in map
			out.write( entry.key )
			out.write( entry.value )
		next
	endfunction

	function read( from as std.binary.Reader mutable ) as std.HashMap( of K, V )
		var length = from.__length( )
		var map as std.HashMap( of K, V )
		var i = 0
		while i < length
			var key = from.read( K )
			var value = from.read( V )
			if not map.insert( key, value ) then
				throw std.binary.DecodeError( "a map has a key twice" )
			endif
			i += 1
		wend
		return map
	endfunction
endcustomize

customize( of T ) std.Binary( of std.HashSet( of T ) )
	function write( out as std.binary.Writer mutable, readonly set as std.HashSet( of T ) )
		var values = set.values( )
		out.write( values )
	endfunction

	function read( from as std.binary.Reader mutable ) as std.HashSet( of T )
		var length = from.__length( )
		var set as std.HashSet( of T )
		var i = 0
		while i < length
			if not set.insert( from.read( T ) ) then
				throw std.binary.DecodeError( "a set has a value twice" )
			endif
			i += 1
		wend
		return set
	endfunction
endcustomize

' Only its constructor keeps its number to standard output or standard error
customize std.Binary( of std.io.StandardStream )
endcustomize

' So that an isolated task can throw it to the program that started it
customize std.Binary( of std.binary.DecodeError )
	function write( out as std.binary.Writer mutable, readonly value as std.binary.DecodeError )
		out.write( value.text )
	endfunction

	function read( from as std.binary.Reader mutable ) as std.binary.DecodeError
		return std.binary.DecodeError( from.read( String ) )
	endfunction
endcustomize
