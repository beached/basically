' PROVIDES: std.json.untagged, std.json.intrusive, std.json.wrapped, std.json.tagged
' PROVIDES: std.json.maps.Untagged, std.json.maps.Intrusive, std.json.maps.Wrapped, std.json.maps.Tagged
' The layouts of a variant.  One has none until a member or a customize block
' asks for one.  An alternative's tag is its name, unless std.json.name gives
' another
import std.char8_view
import std.tuple

namespace std.json
	' The kind of value that a T is in JSON, or two for what can be either
	function __kinds( T as Type const ) as std.json.Kind[]
		var kinds as std.json.Kind[]
		when std.refl.is_customized( std.json.Mapping( of T ) ) then
			alias M = std.json.Mapping( of T )
			when std.json.__mapping_count( M ) <> 0 then
				foreach a in std.refl.annotations( M )
					alias A = std.refl.typeof( a )
					when std.json.__is_value_mapping( A ) then
						when std.refl.has_member( A, "kind" ) then
							var mapping = a
							kinds.append( mapping.kind( ) )
						else
							std.compile_error( "std.json: " + std.refl.typename( A ) + " does not say its kind, which untagged and intrusive need" )
						endwhen
					endwhen
				next
			elsewhen std.json.__is_as_value( T, M ) then
				return std.json.__value_kinds( T, M )
			else
				kinds.append( std.json.Kind.object )
			endwhen
		elsewhen T is String then
			kinds.append( std.json.Kind.string )
		elsewhen T is Boolean then
			kinds.append( std.json.Kind.boolean )
		elsewhen __is_integer( T ) or __is_float( T ) then
			kinds.append( std.json.Kind.number )
		elsewhen std.refl.is_enum( T ) then
			when std.refl.has_annotation( T, std.json.__EnumStringOrNumber ) then
				kinds.append( std.json.Kind.string )
				kinds.append( std.json.Kind.number )
			elsewhen std.refl.has_annotation( T, std.json.__EnumString ) then
				kinds.append( std.json.Kind.string )
			else
				kinds.append( std.json.Kind.number )
			endwhen
		elsewhen T is Byte then
			kinds.append( std.json.Kind.number )
		elsewhen T is Char8 or T is CodePoint or T is std.Char or T is std.Char8View or std.json.__is_bytes( T ) then
			kinds.append( std.json.Kind.string )
		elsewhen std.json.__is_view( T ) then
			kinds.append( std.json.Kind.array )
		elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
			alias Value = std.Nullable( of T ).Value
			kinds = std.json.__kinds( Value )
			kinds.append( std.json.Kind.null )
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) or std.refl.is_instantiation_of( T, std.Tuple ) then
			kinds.append( std.json.Kind.array )
		elsewhen std.refl.has_annotation( T, std.json.__AsValue ) then
			return std.json.__value_kinds( T, std.json.__NoBlock )
		elsewhen std.refl.is_class( T ) then
			kinds.append( std.json.Kind.object )
		else
			std.compile_error( "std.json: the kind of " + std.refl.typename( T ) + " in JSON is not known" )
		endwhen
		return kinds
	endfunction

	' The kinds of a single value T, which are those of the one thing it writes
	function __value_kinds( T as Type const, M as Type const ) as std.json.Kind[]
		_ = std.json.__check_as_value( T, M )
		when std.json.__function_count( M ) <> 0 then
			foreach item in std.refl.block_items( M )
				when not std.refl.has_annotation( item, std.json.__Ignored ) and item.name <> "construct" then
					alias V = std.refl.typeof( std.refl.member( std.refl.value( M ), item )( std.refl.value( T ) ) )
					foreach a in std.refl.annotations( item )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.use ) or std.json.__is_value_mapping( A ) or std.json.__is_number_option( A ) then
							std.compile_error( "std.json: untagged and intrusive cannot tell the kind of " + std.refl.typename( T ) + ", as " + item.name + " picks how it is written" )
						endwhen
					next
					when std.refl.has_annotation( item, std.json.__EnumString ) then
						return std.json.__enum_kinds( true, false )
					elsewhen std.refl.has_annotation( item, std.json.__EnumStringOrNumber ) then
						return std.json.__enum_kinds( true, true )
					else
						return std.json.__kinds( V )
					endwhen
				endwhen
			next
		elsewhen std.refl.member_line_count( M ) <> 0 then
			foreach line in std.refl.member_lines( M )
				when not std.refl.has_annotation( line, std.json.__Ignored ) then
					alias L = std.refl.typeof( line )
					foreach a in std.refl.annotations( line )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.use ) or std.json.__is_value_mapping( A ) or std.json.__is_number_option( A ) then
							std.compile_error( "std.json: untagged and intrusive cannot tell the kind of " + std.refl.typename( T ) + ", as " + line.name + " picks how it is written" )
						endwhen
					next
					when std.refl.has_annotation( line, std.json.__EnumString ) then
						return std.json.__enum_kinds( true, false )
					elsewhen std.refl.has_annotation( line, std.json.__EnumStringOrNumber ) then
						return std.json.__enum_kinds( true, true )
					else
						return std.json.__kinds( L )
					endwhen
				endwhen
			next
		else
			foreach m in std.refl.all_members( T )
				when m.index = std.json.__value_item( T, M ) then
					alias F = std.refl.typeof( m )
					foreach a in std.refl.annotations( m )
						alias A = std.refl.typeof( a )
						when std.refl.is_instantiation_of( A, std.json.use ) or std.json.__is_value_mapping( A ) or std.json.__is_number_option( A ) then
							std.compile_error( "std.json: untagged and intrusive cannot tell the kind of " + std.refl.typename( T ) + ", as " + m.name + " picks how it is written" )
						endwhen
					next
					when std.refl.has_annotation( m, std.json.__EnumString ) then
						return std.json.__enum_kinds( true, false )
					elsewhen std.refl.has_annotation( m, std.json.__EnumStringOrNumber ) then
						return std.json.__enum_kinds( true, true )
					else
						return std.json.__kinds( F )
					endwhen
				endwhen
			next
		endwhen
	endfunction

	function __enum_kinds( text as Boolean, number as Boolean ) as std.json.Kind[]
		var kinds as std.json.Kind[]
		if text then
			kinds.append( std.json.Kind.string )
		endif
		if number then
			kinds.append( std.json.Kind.number )
		endif
		return kinds
	endfunction

	' Each alternative of V has to have another tag
	function __check_tags( V as Type const ) as Boolean
		var tags as String[]
		foreach alt in std.refl.alternatives( V )
			when std.refl.has_annotation( alt, std.json.name ) then
				tags.append( std.refl.annotation( alt, std.json.name ).value )
			else
				tags.append( alt.name )
			endwhen
		next
		for first = 0 to tags.size( )
			for second = first + 1 to tags.size( )
				if tags[first] = tags[second] then
					std.compile_error( "std.json: " + std.refl.typename( V ) + " has two alternatives with the tag \"" + tags[first] + "\"" )
				endif
			next
		next
		return true
	endfunction

	' The kind of a value has to be enough to say which alternative it is
	function __check_untagged( V as Type const ) as Boolean
		var taken as std.json.Kind[]
		var names as String[]
		foreach alt in std.refl.alternatives( V )
			var kinds as std.json.Kind[]
			when std.refl.has_payload( alt ) then
				alias P = std.refl.typeof( alt )
				kinds = std.json.__kinds( P )
			else
				kinds.append( std.json.Kind.null )
			endwhen
			foreach kind in kinds
				for n = 0 to taken.size( )
					if taken[n] = kind then
						std.compile_error( "std.json: " + std.refl.typename( V ) + " cannot be untagged, as " + names[n] + " and " + alt.name + " can be the same kind of JSON value" )
					endif
				next
				taken.append( kind )
				names.append( alt.name )
			next
		next
		return true
	endfunction

	' Whether a class written from its members or its block has this key
	function __has_key( T as Type const, key as String ) as Boolean
		foreach m in std.refl.all_members( T )
			when not std.refl.has_annotation( m, std.json.__Ignored ) then
				when std.refl.has_annotation( m, std.json.name ) then
					if std.refl.annotation( m, std.json.name ).value = key then
						return true
					endif
				else
					if m.name = key then
						return true
					endif
				endwhen
			endwhen
		next
		return false
	endfunction

	' Each payload has to be an object that a tag can be put into
	function __check_intrusive( V as Type const ) as Boolean
		foreach alt in std.refl.alternatives( V )
			when std.refl.has_payload( alt ) then
				alias P = std.refl.typeof( alt )
				var kinds = std.json.__kinds( P )
				if kinds.size( ) <> 1 or kinds[0] <> std.json.Kind.object then
					std.compile_error( "std.json: " + std.refl.typename( V ) + " cannot be intrusive, as the payload of " + alt.name + " is not an object" )
				endif
				when std.refl.is_class( P ) then
					when std.refl.has_annotation( P, std.json.__Strict ) then
						std.compile_error( "std.json: " + std.refl.typename( P ) + " is strict, so it would not take the tag of " + std.refl.typename( V ) )
					endwhen
				endwhen
			endwhen
		next
		return true
	endfunction

	' No payload of the intrusive variant in a T, which may be nullable or an
	' array of them, can have a member with the tag's key
	function __check_tag_key( T as Type const, tag as String ) as Boolean
		when std.refl.is_variant( T ) then
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_payload( alt ) then
					alias P = std.refl.typeof( alt )
					when std.refl.is_class( P ) then
						if std.json.__has_key( P, tag ) then
							std.compile_error( "std.json: " + std.refl.typename( P ) + " has a member with the key \"" + tag + "\", which is the tag of " + std.refl.typename( T ) )
						endif
					endwhen
				endwhen
			next
		elsewhen std.refl.is_customized( std.Nullable( of T ) ) then
			alias Value = std.Nullable( of T ).Value
			return std.json.__check_tag_key( Value, tag )
		elsewhen std.refl.is_valid( std.refl.rank( T ) ) then
			return std.json.__check_tag_key( std.refl.elementtype( T ), tag )
		endwhen
		return true
	endfunction

	' The string at the key tag of the object that reading is at.  All of the
	' object is taken
	function __find_tag( of R )( reader as R mutable, readonly tag as String ) as String
		var start = reader.position( )
		var found = false
		var name = ""
		reader.begin_object( )
		while reader.has_member( )
			var key = reader.read_key( )
			if not found and key = tag then
				name = reader.read_string( )
				found = true
			else
				reader.skip( )
			endif
		wend
		if not found then
			reader.seek( start )
			throw reader.error( std.json.ParseReason.missing_member, "An object is without its tag, \"" + tag + "\"" )
		endif
		return name
	endfunction
endnamespace

namespace std.json.maps
	' The payload as it is, with the kind of JSON value saying which alternative
	' it is.  One with no payload is null
	class Untagged
		function takes( T as Type const ) as Boolean
			return std.refl.is_variant( T )
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias V = std.refl.typeof( value )
			const checked = std.json.__check_untagged( V )
			foreach alt in std.refl.alternatives( V )
				if std.refl.is_alternative( value, alt ) then
					when std.refl.has_payload( alt ) then
						values.write( out, std.refl.payload( value, alt ) )
					else
						out.write_null( )
					endwhen
				endif
			next
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			const checked = std.json.__check_untagged( T )
			var kind = reader.kind( )
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_payload( alt ) then
					alias P = std.refl.typeof( alt )
					const kinds = std.json.__kinds( P )
					foreach k in kinds
						if k = kind then
							return std.refl.make_alternative( T, alt, values.parse( P, reader ) )
						endif
					next
				else
					if kind = std.json.Kind.null then
						reader.read_null( )
						return std.refl.make_alternative( T, alt )
					endif
				endwhen
			next
			throw reader.error( std.json.ParseReason.unknown_alternative, "No alternative of " + std.refl.typename( T ) + " is this kind of value" )
		endfunction
	endclass

	' The tag is a member of the payload's object, such as
	' {"type":"Circle","radius":1}
	class Intrusive
		var tag as String

		function Intrusive( )
		endfunction

		function Intrusive( tag as String )
			self.tag = tag
		endfunction

		operator ()( tag as String ) as std.json.maps.Intrusive
			return std.json.maps.Intrusive( tag )
		endoperator

		function takes( T as Type const ) as Boolean
			return std.refl.is_variant( T )
		endfunction

		function kind( ) as std.json.Kind
			return std.json.Kind.object
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias V = std.refl.typeof( value )
			const checked = std.json.__check_tags( V )
			const fits = std.json.__check_intrusive( V )
			foreach alt in std.refl.alternatives( V )
				if std.refl.is_alternative( value, alt ) then
					when std.refl.has_annotation( alt, std.json.name ) then
						const name = std.refl.annotation( alt, std.json.name ).value
					else
						const name = alt.name
					endwhen
					out.open( "{" )
					out.next_key( true, tag )
					out.write_string( name )
					when std.refl.has_payload( alt ) then
						' The payload's object is this one
						out.join( )
						values.write( out, std.refl.payload( value, alt ) )
					else
						out.close( "}" )
					endwhen
				endif
			next
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			const checked = std.json.__check_tags( T )
			var start = reader.position( )
			var found = std.json.__find_tag( reader, tag )
			var end = reader.position( )
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_annotation( alt, std.json.name ) then
					const name = std.refl.annotation( alt, std.json.name ).value
				else
					const name = alt.name
				endwhen
				if found = name then
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						reader.seek( start )
						return std.refl.make_alternative( T, alt, values.parse( P, reader ) )
					else
						return std.refl.make_alternative( T, alt )
					endwhen
				endif
			next
			reader.seek( start )
			throw reader.error( std.json.ParseReason.unknown_alternative, "Not a tag of " + std.refl.typename( T ) + ": \"" + found + "\"" )
		endfunction
	endclass

	' The tag and the payload are the members of an object of their own, such as
	' {"type":"Circle","value":{"radius":1}}
	class Wrapped
		var tag as String
		var key as String

		function Wrapped( )
		endfunction

		function Wrapped( tag as String, key as String )
			self.tag = tag
			self.key = key
		endfunction

		operator ()( tag as String, key as String ) as std.json.maps.Wrapped
			return std.json.maps.Wrapped( tag, key )
		endoperator

		function takes( T as Type const ) as Boolean
			return std.refl.is_variant( T )
		endfunction

		function kind( ) as std.json.Kind
			return std.json.Kind.object
		endfunction

		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias V = std.refl.typeof( value )
			const checked = std.json.__check_tags( V )
			foreach alt in std.refl.alternatives( V )
				if std.refl.is_alternative( value, alt ) then
					when std.refl.has_annotation( alt, std.json.name ) then
						const name = std.refl.annotation( alt, std.json.name ).value
					else
						const name = alt.name
					endwhen
					out.open( "{" )
					out.next_key( true, tag )
					out.write_string( name )
					when std.refl.has_payload( alt ) then
						out.next_key( false, key )
						values.write( out, std.refl.payload( value, alt ) )
					endwhen
					out.close( "}" )
				endif
			next
		endfunction

		function parse( of R, C )( T as Type const, reader as R mutable, values as C ) as T
			const checked = std.json.__check_tags( T )
			var start = reader.position( )
			' 1 past where each starts, or 0 until it is found
			var tag_at = 0
			var value_at = 0
			var found = ""
			reader.begin_object( )
			while reader.has_member( )
				var member = reader.read_key( )
				if tag_at = 0 and member = tag then
					tag_at = reader.position( ) + 1
					found = reader.read_string( )
				elseif value_at = 0 and member = key then
					value_at = reader.position( ) + 1
					reader.skip( )
				else
					reader.skip( )
				endif
			wend
			var end = reader.position( )
			if tag_at = 0 then
				reader.seek( start )
				throw reader.error( std.json.ParseReason.missing_member, "An object is without its tag, \"" + tag + "\"" )
			endif
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_annotation( alt, std.json.name ) then
					const name = std.refl.annotation( alt, std.json.name ).value
				else
					const name = alt.name
				endwhen
				if found = name then
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						if value_at = 0 then
							reader.seek( start )
							throw reader.error( std.json.ParseReason.missing_member, "An object is without its \"" + key + "\"" )
						endif
						reader.seek( value_at - 1 )
						var payload = values.parse( P, reader )
						reader.seek( end )
						return std.refl.make_alternative( T, alt, payload )
					else
						return std.refl.make_alternative( T, alt )
					endwhen
				endif
			next
			reader.seek( tag_at - 1 )
			throw reader.error( std.json.ParseReason.unknown_alternative, "Not a tag of " + std.refl.typename( T ) + ": \"" + found + "\"" )
		endfunction
	endclass

	' The tag is another member of the class that has the variant, such as
	' {"type":"Circle","shape":{"radius":1}}.  An alternative with no payload is
	' null there.  It goes on a member of a class or a line of its block
	class Tagged
		var tag as String

		function Tagged( )
		endfunction

		function Tagged( tag as String )
			self.tag = tag
		endfunction

		operator ()( tag as String ) as std.json.maps.Tagged
			return std.json.maps.Tagged( tag )
		endoperator

		function takes( T as Type const ) as Boolean
			return std.refl.is_variant( T )
		endfunction

		' The payload alone, as the class writes the tag
		function write( of O, C )( out as O mutable, readonly value, values as C )
			alias V = std.refl.typeof( value )
			foreach alt in std.refl.alternatives( V )
				if std.refl.is_alternative( value, alt ) then
					when std.refl.has_payload( alt ) then
						values.write( out, std.refl.payload( value, alt ) )
					else
						out.write_null( )
					endwhen
				endif
			next
		endfunction

		' The payload, given the tag that the class has found
		function parse_tagged( of R, C )( T as Type const, reader as R mutable, values as C, readonly found as String ) as T
			const checked = std.json.__check_tags( T )
			foreach alt in std.refl.alternatives( T )
				when std.refl.has_annotation( alt, std.json.name ) then
					const name = std.refl.annotation( alt, std.json.name ).value
				else
					const name = alt.name
				endwhen
				if found = name then
					when std.refl.has_payload( alt ) then
						alias P = std.refl.typeof( alt )
						return std.refl.make_alternative( T, alt, values.parse( P, reader ) )
					else
						reader.read_null( )
						return std.refl.make_alternative( T, alt )
					endwhen
				endif
			next
			throw reader.error( std.json.ParseReason.unknown_alternative, "Not a tag of " + std.refl.typename( T ) + ": \"" + found + "\"" )
		endfunction
	endclass
endnamespace

namespace std.json
	' Variants.  Each has a layout only when it is asked for
	const untagged = std.json.maps.Untagged( )
	const intrusive = std.json.maps.Intrusive( )
	const wrapped = std.json.maps.Wrapped( )
	const tagged = std.json.maps.Tagged( )

	' The name of the alternative that value holds, as its tag
	function __tag_of( readonly value ) as String
		alias V = std.refl.typeof( value )
		const checked = std.json.__check_tags( V )
		var result = ""
		foreach alt in std.refl.alternatives( V )
			if std.refl.is_alternative( value, alt ) then
				when std.refl.has_annotation( alt, std.json.name ) then
					result = std.refl.annotation( alt, std.json.name ).value
				else
					result = alt.name
				endwhen
			endif
		next
		return result
	endfunction
endnamespace
