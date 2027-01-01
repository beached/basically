' EXPECT: exit 0
' OUTPUT: 3000 5000 2000 5000 0
' Elements that hold nothing have no storage, however the array grows
class Empty
endclass

function Main( ) as Int32
	var a = Empty[0]
	for i = 0 to 3000
		a.append( Empty( ) )
	next

	var b = a
	b.resize( 5000 )
	var m = Empty[1, 1]
	m.resize( 40, 50 )
	var c = Empty[0] align(64)
	c.resize( 2000 )
	c.resize( 5000 )
	c.resize( 0 )
	std.io.dumpln( " ", a.size( ), b.size( ), m.size( ), 5000, c.size( ) )
	return 0
endfunction
