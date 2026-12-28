' EXPECT: exit 0
' OUTPUT: filled 5 131 126
' OUTPUT: copy 0 5
' OUTPUT: size 0 9
' OUTPUT: two true 6
' OUTPUT: part 0 1 0
' OUTPUT: late 0 7
' OUTPUT: reads 0 1
' OUTPUT: branch 0 0
' OUTPUT: other 0 4
' A fixed array member that every constructor fills before anything can read it
' is not given its default value first.  These check that one is still given it
' when a constructor does not do that

' Every element is written first, so there is no default
class Filled
	var code = 0 as Int64
	var pad as Int64[const 127]

	function Filled( i as Int64 )
		code = i
		for j = 0 to 127
			pad[j] = i + j
		next
	endfunction
endclass

class Sized
	var values as Int32[const 10]

	function Sized( )
		for j = 0 to values.size()
			values[j] = j as Int32
		next
	endfunction
endclass

class Two
	var a as Boolean[const 4]
	var b as Int64[const 7]

	function Two( )
		for j = 0 to 4
			a[j] = true
		next
		for j = 0 to 7
			b[j] = j
		next
	endfunction
endclass

' The constructor fills it and the copy constructor does not
class Held
	private var handle as Handle
	var pad as Int64[const 8]

	function Held( )
		for j = 0 to 8
			pad[j] = j
		next
	endfunction

	unsafe function Held( other as Held )
		pad[1] = other.pad[5]
	endfunction
endclass

' Only some of the elements
class Part
	var pad as Int64[const 8]

	function Part( )
		for j = 1 to 2
			pad[j] = j
		next
	endfunction
endclass

' Filled, but only after it is read
class Late
	var seen = 1 as Int64
	var pad as Int64[const 8]

	function Late( )
		seen = pad[7]
		for j = 0 to 8
			pad[j] = j
		next
	endfunction
endclass

' The fill reads the array
class Reads
	var pad as Int64[const 8]

	function Reads( )
		for j = 0 to 8
			pad[j] = pad[7 - j] + j
		next
	endfunction
endclass

' Not always filled
class Branch
	var pad as Int64[const 8]

	function Branch( fill as Boolean )
		if fill then
			for j = 0 to 8
				pad[j] = j
			next
		endif
	endfunction
endclass

' One constructor fills it and the other does not
class Other
	var pad as Int64[const 8]

	function Other( )
		for j = 0 to 8
			pad[j] = j
		next
	endfunction

	function Other( n as Int64 )
		pad[1] = n
	endfunction
endclass

' Leaves memory that is not zero for the next objects to be given
noinline function Dirty( ) as Int64
	var junk = Int64[1024]
	for j = 0 to 1024
		junk[j] = -1
	next
	return junk[1023]
endfunction

function Main( ) as Int32
	_ = Dirty( )
	var f = std.box( Filled( 5 ) )
	std.io.println( "filled {} {} {}", f.value().code, f.value().pad[126], f.value().pad[121] )
	_ = Dirty( )
	var h = Held( )
	_ = Dirty( )
	var g = std.box( h )
	std.io.println( "copy {} {}", g.value().pad[0], g.value().pad[1] )
	var s = std.box( Sized( ) )
	std.io.println( "size {} {}", s.value().values[0], s.value().values[9] )
	var t = std.box( Two( ) )
	std.io.println( "two {} {}", t.value().a[3], t.value().b[6] )
	_ = Dirty( )
	var p = std.box( Part( ) )
	std.io.println( "part {} {} {}", p.value().pad[0], p.value().pad[1], p.value().pad[7] )
	var l = std.box( Late( ) )
	std.io.println( "late {} {}", l.value().seen, l.value().pad[7] )
	var r = std.box( Reads( ) )
	std.io.println( "reads {} {}", r.value().pad[0], r.value().pad[1] )
	var b = std.box( Branch( false ) )
	std.io.println( "branch {} {}", b.value().pad[0], b.value().pad[7] )
	var o = std.box( Other( 4 ) )
	std.io.println( "other {} {}", o.value().pad[0], o.value().pad[1] )
	return 0
endfunction
