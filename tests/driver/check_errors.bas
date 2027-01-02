' Each function has one error, and --check finds all of them.  Nothing is
' wrong with UsesBroken, and Main cannot be checked past its call of Broken

function Typed( n as Int64 ) as Int64
	var s = n + "text"
	return n
endfunction

function UsesTyped() as Int64
	var x = Typed( 1 )
	return x + missing_one
endfunction

function Broken( n as Int64 )
	return n + missing_two
endfunction

function UsesBroken()
	return Broken( 1 )
endfunction

function IsOk( of T )( value as T ) as T
	return value.nothing
endfunction

function First()
	std.io.println( "{}", IsOk( 1 ) )
endfunction

function Second()
	std.io.println( "{}", IsOk( 2 ) )
	var b = 3 + "text"
endfunction

function Asks() as Boolean
	return std.refl.is_valid( Typed( "text" ) )
endfunction

function Main()
	var x = Broken( 2 )
	std.io.println( "{}", x )
endfunction
