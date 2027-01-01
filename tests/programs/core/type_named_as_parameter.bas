' EXPECT: exit 0
' A class can have the name of a generic parameter of the code it is given to
' OUTPUT: 7 O
' OUTPUT: 7 O
' OUTPUT: 7 R

class O
	var x = 7
endclass

class R
	var x = 7
endclass

class Holds
	var r as R
endclass

function show( of O )( _ as O mutable, value )
	alias T = std.refl.typeof( value )
	std.io.println( "{} {}", value.x, std.refl.typename( T ) )
endfunction

function forward( of O )( out as O mutable, value )
	show( out, value )
endfunction

' Each member is made again as the type reflection gives for it
function members( of R )( _ as R mutable, value )
	alias T = std.refl.typeof( value )
	foreach m in std.refl.members( T )
		alias M = std.refl.typeof( m )
		var copy as M
		copy = std.refl.member( value, m )
		std.io.println( "{} {}", copy.x, std.refl.typename( M ) )
	next
endfunction

function Main( ) as Int32
	var sink = 0
	show( sink, O( ) )
	forward( sink, O( ) )
	members( sink, Holds( ) )
	return 0
endfunction
