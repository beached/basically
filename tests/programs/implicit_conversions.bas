' EXPECT: exit 0
' OUTPUT: op_as=10,20,30,40
' OUTPUT: ctor=100,200
' OUTPUT: overload=exact,implicit
' OUTPUT: views=hello,abc,xyz,literal,world
' OUTPUT: after_lock=hello!

import std.char8_view

class Meters
	var value = 0 as Int64

	function Meters( v as Int64 )
		value = v
	endfunction

	implicit operator as Int64
		return value
	endoperator
endclass

class BoxedInt
	var n = 0 as Int64

	implicit function BoxedInt( v as Int64 )
		n = v
	endfunction
endclass

function TakeInt( x as Int64 ) as Int64
	return x
endfunction

function ReturnInt( m as Meters ) as Int64
	return m
endfunction

function TakeBoxed( b as BoxedInt ) as Int64
	return b.n
endfunction

function Pick( _ as Meters ) as String
	return "exact"
endfunction

function Pick( _ as Int64 ) as String
	return "implicit"
endfunction

function PickOnlyInt( _ as Int64 ) as String
	return "implicit"
endfunction

function ReadView( v as std.Char8View ) as String
	return v.trim_copy( ) as String
endfunction

function Main( ) as Int32
	' 1. implicit operator as
	var m = Meters( 10 )
	var a as Int64
	a = m
	var b = TakeInt( Meters( 20 ) )
	var c = 0 as Int64
	c = Meters( 30 )
	var d = ReturnInt( Meters( 40 ) )
	std.io.println( "op_as={},{},{},{}", a, b, c, d )

	' 2. implicit single-arg constructor
	var bi = TakeBoxed( 100 )
	var b2 = TakeBoxed( 200 )
	std.io.println( "ctor={},{}", bi, b2 )

	' 3. Overload resolution: exact beats implicit
	std.io.println( "overload={},{}", Pick( m ), PickOnlyInt( m ) )

	' 4. Implicit String / Char8[] / Char8[const N] / literal -> std.Char8View
	var s = "  hello  "
	var units = { 97 as Char8, 98 as Char8, 99 as Char8 }
	var fixed as Char8[const 3]
	fixed[0] = 120 as Char8
	fixed[1] = 121 as Char8
	fixed[2] = 122 as Char8
	var s2 = "world"
	var v_from_var = ""
	scope
		var cv as std.Char8View
		cv = s2
		v_from_var = cv as String
	endscope
	std.io.println( "views={},{},{},{},{}", ReadView( s ), ReadView( units ), ReadView( fixed ), ReadView( "  literal  " ), v_from_var )

	' 5. Owner lock released after endscope
	var msg = "hello"
	scope
		var mv as std.Char8View
		mv = msg
		_ = mv.size( )
	endscope
	msg.append( "!" )
	std.io.println( "after_lock={}", msg )

	return 0
endfunction
