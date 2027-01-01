' EXPECT: exit 0
' OUTPUT: 3 2 1
' OUTPUT: -5 7 42 6
' OUTPUT: 12 9 3 7
function Apply( x as Int32, f )
	return f( x )
endfunction

function Call( f )
	return f( )
endfunction

function Main( ) as Int32
	var values = { 2, 3, 1 }
	values.sort( |a, b| a > b )
	std.io.dumpln( " ", values[0], values[1], values[2] )

	var negate = |x|-x
	var odd = |x as Int32| x | 1
	var answer = || 42
	var add = |x, y as Int32 = 1|x+y
	std.io.dumpln( " ", negate( 5 ), odd( 6 ), answer( ), add( 5 ) )

	var total = 0
	var push = |n| total = total + n
	push( 12 )
	var adder = |x| |y| x + y
	std.io.dumpln( " ", total, Apply( 4, |x| x + 5 ), Call( ||-(-3) ), adder( 3 )( 4 ) )
	return 0
endfunction
