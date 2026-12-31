' EXPECT: exit 0
' OUTPUT: class_ann: true camelCase
' OUTPUT: enum_ann: true true false
' OUTPUT: Color: Red->crimson(0) Green->Green(2)[hidden] Blue->Blue(3)
' OUTPUT: json: {"user_id": 42, "full_name": "Alice", "role": "administrator"}
' OUTPUT: aliases(id): uid id_num
' OUTPUT: methods: Greet[deprecated:use Hello] Hello
' OUTPUT: generic: 10
alias refl = std.refl

class Rename
	var name as String

	function Rename( name as String )
		self.name = name
	endfunction
endclass

class HideTag
endclass
const Hide = HideTag( )

class AltName
	var name as String

	function AltName( name as String )
		self.name = name
	endfunction
endclass

class RenameAll
	var style as String

	function RenameAll( style as String )
		self.style = style
	endfunction
endclass

class Deprecated
	var reason as String

	function Deprecated( reason as String )
		self.reason = reason
	endfunction
endclass

class FlagsTag
endclass
const Flags = FlagsTag( )

class MaxLen
	var limit as Int64

	function MaxLen( limit as Int64 )
		self.limit = limit
	endfunction
endclass

@Flags
enum Color
	@Rename( "crimson" ) Red
	@Hide \
	Green = 2
	Blue
endenum

enum Role
	@Rename( "administrator" )
	Admin
	Member
endenum

@RenameAll( "camelCase" )
class User
	@Rename( "user_id" ) @AltName( "uid" ) @AltName( "id_num" )
	var id = 42
	@Rename( "full_name" ) var name = "Alice"
	@Hide
	var secret = "token"
	var role = Role.Admin

	@Deprecated( "use Hello" )
	function Greet( ) as String
		return "hi"
	endfunction

	function Hello( ) as String
		return "hello"
	endfunction
endclass

class Fixed( of N as Int64 const )
	@MaxLen( N )
	var tag = "ok"
endclass

function Serialize( value ) as String
	if value is String then
		return "\"" + value + "\""
	elseif refl.is_class( refl.typeof( value ) ) then
		var out = "{"
		var first = true
		foreach m in refl.members( refl.typeof( value ) )
			if refl.has_annotation( m, HideTag ) then
				continue
			endif
			var key = m.name
			if refl.has_annotation( m, Rename ) then
				key = refl.annotation( m, Rename ).name
			endif
			if not first then
				out.append( ", " )
			endif
			first = false
			out.append( "\"" + key + "\": " + Serialize( refl.member( value, m ) ) )
		next
		return out + "}"
	elseif refl.is_enum( refl.typeof( value ) ) then
		foreach e in refl.enumerators( refl.typeof( value ) )
			if value = e.value then
				if refl.has_annotation( e, Rename ) then
					return "\"" + refl.annotation( e, Rename ).name + "\""
				endif
				return "\"" + e.name + "\""
			endif
		next
		return "\"\""
	else
		return value as String
	endif
endfunction

function Main( ) as Int32
	std.io.println( "class_ann: {} {}", refl.has_annotation( User, RenameAll ), refl.annotation( User, RenameAll ).style )
	std.io.println( "enum_ann: {} {} {}", refl.is_enum( Color ), refl.has_annotation( Color, FlagsTag ), refl.is_enum( User ) )

	var colors = "Color:"
	foreach e in refl.enumerators( Color )
		var label = e.name
		if refl.has_annotation( e, Rename ) then
			label = refl.annotation( e, Rename ).name
		endif
		colors.append( " " + e.name + "->" + label + "(" + ( e.value as Int32 as String ) + ")" )
		if refl.has_annotation( e, HideTag ) then
			colors.append( "[hidden]" )
		endif
	next
	std.io.println( "{}", colors )

	var u as User
	std.io.println( "json: {}", Serialize( u ) )

	var aliases = "aliases(id):"
	foreach m in refl.members( User )
		if m.name = "id" then
			foreach a in refl.annotations( m, AltName )
				aliases.append( " " + a.name )
			next
		endif
	next
	std.io.println( "{}", aliases )

	var methods = "methods:"
	foreach f in refl.member_functions( User )
		methods.append( " " + f.name )
		foreach a in refl.annotations( f )
			if a is Deprecated then
				methods.append( "[deprecated:" + a.reason + "]" )
			endif
		next
	next
	std.io.println( "{}", methods )

	var fx as Fixed( of 10 )
	foreach m in refl.members( refl.typeof( fx ) )
		std.io.println( "generic: {}", refl.annotation( m, MaxLen ).limit )
	next
	return 0
endfunction
