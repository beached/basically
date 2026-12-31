' EXPECT: error std.refl.member with a member line reaches only the member the line names, not Other.x
class Foo
	var x = 1
endclass

customizable class H( of T )
endclass

class Other
	private var x = 2
endclass

customize H( of Foo )
	member x
endcustomize

function peek( M as Type const, value )
	foreach line in std.refl.member_lines( M )
		std.io.println( std.refl.member( value, line ) )
	next
endfunction

function use( )
	peek( H( of Foo ), Other( ) )
endfunction

function Main( ) as Int32
	return 0
endfunction
