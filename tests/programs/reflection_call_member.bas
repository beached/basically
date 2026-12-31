' EXPECT: exit 0
' OUTPUT: area 12
' OUTPUT: scaled 24
' OUTPUT: 4
' std.refl.member( value, f )( args ) calls the function f, from
' std.refl.member_functions, of value
class Rect
	var w = 3
	var h = 4

	function area( ) as Int64
		return w * h
	endfunction

	function scaled( by as Int64 ) as Int64
		return w * h * by
	endfunction

	function grow( )
		w = w + 1
	endfunction
endclass

function Main( ) as Int32
	var r as Rect
	foreach f in std.refl.member_functions( Rect )
		when f.name = "area" then
			std.io.dumpln( " ", f.name, std.refl.member( r, f )( ) )
		elsewhen f.name = "scaled" then
			std.io.dumpln( " ", f.name, std.refl.member( r, f )( 2 ) )
		else
			std.refl.member( r, f )( )
		endwhen
	next
	std.io.println( r.w )
	return 0
endfunction
