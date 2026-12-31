' EXPECT: exit 0
' OUTPUT: class_union: true true false false false
' OUTPUT: union_check: false false true false false
' OUTPUT: union_print: <Bits>
' OUTPUT: fixed: true true false false 4 2 3 3
' OUTPUT: enum_underlying: Int32 UInt8 Int64 true
' OUTPUT: sizeof: 1 4 8 0 12 8 4
' OUTPUT: member_count: 2 3 2
' OUTPUT: members_idx: 0:x 1:y
' OUTPUT: funcs_idx: 0:Total 1:HiddenCount
' OUTPUT: enums_idx: 0:Red(0) 1:Green(2) 2:Blue(3)
' OUTPUT: inst: true false true true true true false false
' OUTPUT: aliases: Int32 std.String std.String Int64 Int32 Int32
' OUTPUT: deser: 0 nothing 0 0
import std.hash_map

alias refl = std.refl

class Empty
endclass

class Point
	var x = 1.5
	var y = 2.5
	private var secret = 7

	function Total( ) as Float64
		return x + y
	endfunction

	function HiddenCount( ) as Int64
		return refl.member_count( Point )
	endfunction
endclass

class CPoint layout c
	var a as Int32
	var b as Int32
	var c as Int32
endclass

class Bits layout union
	var i as Int64
	var f as Float64
endclass

class Pair( of A, B )
	var first as A
	var second as B
endclass

class Fixed( of N as Int64 const )
	var data as Int32[const N]
endclass

enum DefaultEnum
	One
	Two
endenum

enum SmallEnum as UInt8
	Red
	Green = 2
	Blue
endenum

enum BigEnum as Int64
	Zero
endenum

function MakeDefault( T as Type const ) as T
	if refl.is_instantiation_of( T, Optional ) then
		var inner as T.Value
		_ = inner
		return T( )
	elseif refl.is_instantiation_of( T, std.Box ) then
		var inner as T.Value
		return T( inner )
	elseif refl.is_instantiation_of( T, std.HashMap ) then
		var k as T.Key
		var v as T.Value
		_ = k
		_ = v
		var m as T
		return m
	else
		var v as T
		return v
	endif
endfunction

function Main( ) as Int32
	std.io.println( "class_union: {} {} {} {} {}",
		refl.is_class( Point ), refl.is_class( CPoint ), refl.is_class( Bits ),
		refl.is_class( Int32 ), refl.is_class( Int32[const 4] ) )
	std.io.println( "union_check: {} {} {} {} {}",
		refl.is_union( Point ), refl.is_union( CPoint ), refl.is_union( Bits ),
		refl.is_union( Int32 ), refl.is_union( Bits[const 2] ) )

	var b as Bits
	std.io.println( "union_print: {}", b )

	alias Arr1 = Int32[const 4]
	alias Arr2 = Int32[const 2, 3]
	const ext1 = refl.extent( Arr1 )
	const ext20 = refl.extent( Arr2, 0 )
	const ext21 = refl.extent( Arr2, 1 )
	var copy_row as Int32[const refl.extent( Arr2, 1 )]
	std.io.println( "fixed: {} {} {} {} {} {} {} {}",
		refl.is_fixed_array( Arr1 ), refl.is_fixed_array( Arr2 ),
		refl.is_fixed_array( Int32[] ), refl.is_fixed_array( Point ),
		ext1, ext20, ext21, copy_row.size( ) )

	var u1 as refl.underlying_type( DefaultEnum )
	alias U2 = refl.underlying_type( SmallEnum )
	var u2s as refl.underlying_type( SmallEnum )[]
	_ = u2s
	var u3 as refl.underlying_type( BigEnum )
	std.io.println( "enum_underlying: {} {} {} {}",
		refl.typename( u1 ), refl.typename( U2 ), refl.typename( u3 ),
		U2 is UInt8 )

	var p as Point
	var i32 = 0i32
	const sz_cpoint = refl.sizeof( CPoint )
	std.io.println( "sizeof: {} {} {} {} {} {} {}",
		refl.sizeof( UInt8 ), refl.sizeof( Int32 ), refl.sizeof( Int64 ),
		refl.sizeof( Empty ), sz_cpoint, refl.sizeof( Bits ), refl.sizeof( i32 ) )

	const pub_count = refl.member_count( Point )
	var seen as Boolean[const refl.member_count( Point )]
	_ = seen
	std.io.println( "member_count: {} {} {}", pub_count, p.HiddenCount( ), refl.member_count( Bits ) )

	var m_out = "members_idx:"
	foreach m in refl.members( Point )
		if m.index = 0 then
			var first_val as refl.typeof( m )
			_ = first_val
		elseif m.index = 99 then
			p.NoSuchMethod( )
		endif
		m_out.append( " " + ( m.index as String ) + ":" + m.name )
	next
	std.io.println( "{}", m_out )

	var f_out = "funcs_idx:"
	foreach f in refl.member_functions( Point )
		f_out.append( " " + ( f.index as String ) + ":" + f.name )
	next
	std.io.println( "{}", f_out )

	var e_out = "enums_idx:"
	foreach e in refl.enumerators( SmallEnum )
		e_out.append( " " + ( e.index as String ) + ":" + e.name + "(" + ( ( e.value as refl.underlying_type( SmallEnum ) ) as String ) + ")" )
	next
	std.io.println( "{}", e_out )

	alias OptInt = Optional( of Int32 )
	alias BoxStr = std.Box( of String )
	alias MapSI = std.HashMap( of String, Int64 )
	alias SetI = std.HashSet( of Int32 )
	alias PairIS = Pair( of Int32, String )
	alias Fix5 = Fixed( of 5 )

	std.io.println( "inst: {} {} {} {} {} {} {} {}",
		refl.is_instantiation_of( OptInt, Optional ),
		refl.is_instantiation_of( OptInt, std.Box ),
		refl.is_instantiation_of( BoxStr, std.Box ),
		refl.is_instantiation_of( MapSI, std.HashMap ),
		refl.is_instantiation_of( PairIS, Pair ),
		refl.is_instantiation_of( Fix5, Fixed ),
		refl.is_instantiation_of( Point, Optional ),
		refl.is_instantiation_of( Int32, Optional ) )

	std.io.println( "aliases: {} {} {} {} {} {}",
		refl.typename( OptInt.Value ),
		refl.typename( BoxStr.Value ),
		refl.typename( MapSI.Key ),
		refl.typename( MapSI.Value ),
		refl.typename( SetI.Key ),
		refl.typename( SetI.Value ) )

	var d1 = MakeDefault( Int32 )
	var d2 = MakeDefault( OptInt )
	var d3 = MakeDefault( std.Box( of Int32 ) )
	var d4 = MakeDefault( MapSI )
	std.io.println( "deser: {} {} {} {}", d1, d2, d3.value( ), d4.size( ) )
	return 0
endfunction
