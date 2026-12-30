' A READONLY VAR that is moved into another variable shares its storage with it,
' which can change it, so LLVM must not be told that it is invariant
class Point
	var x = 1
	var y = 2
endclass

function Moved( ) as Int64
	readonly var a = Point( )
	var b = a
	b.x = 40
	return b.x + b.y
endfunction

function Kept( ) as Int64
	readonly var a = Point( )
	return a.x + a.y
endfunction

function Main( ) as Int32
	std.io.println( "{} {}", Moved( ), Kept( ) )
	return 0
endfunction
