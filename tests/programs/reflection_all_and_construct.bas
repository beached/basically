' EXPECT: exit 0
' OUTPUT: counts: 1 3 2 2
' OUTPUT: all_members: 0:id(pub) 1:secret(priv,inc) 2:internal(priv)
' OUTPUT: all_funcs: 0:PublicFn 1:PrivateFn
' OUTPUT: mutated_secret: 99
' OUTPUT: memberwise: 3.0 4.0 42 alice 7 false false
' OUTPUT: ltr: 1 2 3
' OUTPUT: lambda_const: 15
' OUTPUT: ctor_ann: 100 hi!
' OUTPUT: enum_try: true 0 true 2 false false false true 3 true 2 true 10 false
alias refl = std.refl

class IncludeTag
endclass
const Include = IncludeTag( )

class ConstructWith( of F )
	var make as F
	function ConstructWith( f as F )
		make = f
	endfunction
endclass

function construct_with( of F )( f as F ) as ConstructWith( of F )
	return ConstructWith( of F )( f )
endfunction

class Account
	var id = 1
	@Include
	private var secret = 7
	private var internal = 99

	function PublicFn( ) as Int64
		return id
	endfunction

	private function PrivateFn( ) as Int64
		return secret
	endfunction
endclass

class Point
	var x = 0.0
	var y = 0.0
endclass

class Record
	readonly var id = 0
	readonly var name = ""
endclass

class Wrapper
	var value = 0
endclass

class Order3
	var a = 0
	var b = 0
	var c = 0
endclass

class CustomBox
	private var n = 0
	private var label = ""

	function CustomBox( n as Int64, label as String )
		self.n = n
		self.label = label
	endfunction

	function get_n( ) as Int64
		return n
	endfunction

	function get_label( ) as String
		return label
	endfunction
endclass

@construct_with( function( n as Int64, s as String ) CustomBox( n * 10, s + "!" ) )
class AnnotatedTarget
	var x = 0
	var s = ""
endclass

enum Color as UInt8
	Red = 0
	Green = 2
	Blue = 3
endenum

namespace net
	enum Status as Int16
		Ok = 10
		Err = 20
	endenum
endnamespace

function NextStep( counter as Int64 mutable ) as Int64
	counter = counter + 1
	return counter
endfunction

function ParseEnum( E as Type const, raw as Int64 ) as Optional( of E )
	return E.try_from( raw )
endfunction

function Main( ) as Int32
	std.io.println( "counts: {} {} {} {}",
		refl.member_count( Account ), refl.all_member_count( Account ),
		refl.member_count( Point ), refl.all_member_count( Point ) )

	var acc as Account
	var m_out = "all_members:"
	foreach m in refl.all_members( Account )
		m_out.append( " " + ( m.index as String ) + ":" + m.name )
		if refl.is_private( m ) then
			if refl.has_annotation( m, IncludeTag ) then
				m_out.append( "(priv,inc)" )
				refl.member( acc, m ) = 99
			else
				m_out.append( "(priv)" )
			endif
		else
			m_out.append( "(pub)" )
		endif
	next
	std.io.println( "{}", m_out )

	var f_out = "all_funcs:"
	foreach f in refl.all_member_functions( Account )
		f_out.append( " " + ( f.index as String ) + ":" + f.name )
	next
	std.io.println( "{}", f_out )

	var read_secret = 0
	foreach m in refl.all_members( Account )
		if m.name = "secret" then
			read_secret = refl.member( acc, m )
		endif
	next
	std.io.println( "mutated_secret: {}", read_secret )

	var p = Point( 3.0, 4.0 )
	var rec = Record( 42, "alice" )
	var w = Wrapper( 7 )
	std.io.println( "memberwise: {} {} {} {} {} {} {}",
		p.x, p.y, rec.id, rec.name, w.value,
		refl.is_valid( 7 as Wrapper ),
		refl.is_valid( Account( 1, 2, 3 ) ) )

	var seq = 0
	var o = Order3( NextStep( seq ), NextStep( seq ), NextStep( seq ) )
	std.io.println( "ltr: {} {} {}", o.a, o.b, o.c )

	const add_five = function( x as Int64 ) x + 5
	std.io.println( "lambda_const: {}", add_five( 10 ) )

	foreach a in refl.annotations( AnnotatedTarget )
		if refl.is_instantiation_of( refl.typeof( a ), ConstructWith ) then
			var made = a.make( 10, "hi" )
			std.io.println( "ctor_ann: {} {}", made.get_n( ), made.get_label( ) )
		endif
	next

	alias C = Color
	var e0 = Color.try_from( 0 )
	var e2 = Color.try_from( 2 )
	var e1 = Color.try_from( 1 )
	var eneg = Color.try_from( -1 )
	var ebig = Color.try_from( 999 )
	var e3 = C.try_from( 3 )
	var egen = ParseEnum( Color, 2 )
	var ens1 = net.Status.try_from( 10 )
	var ens2 = net.Status.try_from( 15 )
	std.io.println( "enum_try: {} {} {} {} {} {} {} {} {} {} {} {} {} {}",
		e0.has_value( ), e0.value( ) as UInt8,
		e2.has_value( ), e2.value( ) as UInt8,
		e1.has_value( ), eneg.has_value( ), ebig.has_value( ),
		e3.has_value( ), e3.value( ) as UInt8,
		egen.has_value( ), egen.value( ) as UInt8,
		ens1.has_value( ), ens1.value( ) as Int16,
		ens2.has_value( ) )
	return 0
endfunction
