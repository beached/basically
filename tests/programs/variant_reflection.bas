' EXPECT: exit 0
' OUTPUT: true false 3
' OUTPUT: Null -1
' OUTPUT: Number=1@7 1
' OUTPUT: Text=
' OUTPUT: Number=0@7
' OUTPUT: Null
' OUTPUT: 9 6
' OUTPUT: Null Text=n5 2
' OUTPUT: n6
' OUTPUT: why 0
' OUTPUT: caught
' OUTPUT: Null
' OUTPUT: call in a case still works
variant Value
	Null
	@7
	Number as Int64
	Text as String
endvariant

variant Tree
	Leaf as Int64
	Node as Tree[]

	function sum() as Int64
		switch self
		case Tree.Leaf( n )
			return n
		case Tree.Node( kids )
			var total = 0
			foreach k in kids
				total = total + k.sum()
			next
			return total
		endswitch
	endfunction

	function bump()
		switch self
		case Tree.Leaf( n mutable )
			n = n + 1
		case Tree.Node( kids mutable )
			foreach k in kids
				k.bump()
			next
		endswitch
	endfunction
endvariant

class Holder
	var value as Value
	var others as Value[]
endclass

class Bad
	var why as String
endclass

function make( n as Int64 ) as Value
	if n = 0 then
		return Value.Null
	elseif n = 1 then
		return Value.Number( 1 )
	endif
	return Value.Text( "n" + std.format( "{}", n ) )
endfunction

function fail_text() as String
	throw Bad( )
endfunction

function describe( v as Value ) as String
	var out = ""
	foreach alt in std.refl.alternatives( Value )
		if std.refl.is_alternative( v, alt ) then
			out = out + alt.name
			if std.refl.has_payload( alt ) then
				out = out + "=" + std.format( "{}", std.refl.payload( v, alt ) )
			endif
			foreach a in std.refl.annotations( alt )
				out = out + std.format( "@{}", a )
			next
		endif
	next
	return out
endfunction

function build( which as String ) as Value
	foreach alt in std.refl.alternatives( Value )
		if std.refl.has_payload( alt ) then
			if alt.name = which then
				var payload as std.refl.typeof( alt )
				return std.refl.make_alternative( Value, alt, payload )
			endif
		else
			if alt.name = which then
				return std.refl.make_alternative( Value, alt )
			endif
		endif
	next
	return Value.Null
endfunction

function take_number( v as Value ) as Int64
	if v is Value.Number( n ) then
		return n
	elseif v is Value.Text( s ) then
		return s.size()
	endif
	return -1
endfunction

function Main() as Int32
	std.io.println( "{} {} {}", std.refl.isvariant( Value ), std.refl.isclass( Value ), std.refl.alternative_count( Value ) )
	for i = 0 to 2
		var v = make( i )
		std.io.println( "{} {}", describe( v ), take_number( v ) )
	next
	std.io.println( describe( build( "Text" ) ) )
	std.io.println( describe( build( "Number" ) ) )
	std.io.println( describe( build( "Null" ) ) )

	var t = Tree.Node( {Tree.Leaf( 1 ), Tree.Node( {Tree.Leaf( 2 ), Tree.Leaf( 3 )} )} )
	var before = t
	t.bump()
	std.io.println( "{} {}", t.sum(), before.sum() )

	var h = Holder()
	h.value = make( 5 )
	h.others.append( h.value )
	h.others.append( make( 6 ) )
	var h2 = h
	h.value = Value.Null
	std.io.println( "{} {} {}", describe( h.value ), describe( h2.value ), h2.others.size() )
	switch h.others[1]
	case Value.Text( s )
		std.io.println( s )
	default
		std.io.println( "?" )
	endswitch

	try
		h.value = Value.Text( fail_text() )
	catch( e as Bad )
		std.io.println( "why {}", e.why.size() )
		std.io.println( "caught" )
	endtry
	std.io.println( describe( h.value ) )

	var moved = make( 9 )
	h.others.append( moved )
	switch 3
	case Int64( "3".size() ) + 2
		std.io.println( "call in a case still works" )
	default
		std.io.println( "default" )
	endswitch
	return 0
endfunction
