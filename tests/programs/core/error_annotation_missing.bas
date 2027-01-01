' EXPECT: error std.refl.annotation: no @Rename annotation found
class Rename
	var name as String
	function Rename( name as String )
		self.name = name
	endfunction
endclass

class Foo
	var x = 1
endclass

function Main( ) as Int32
	foreach m in std.refl.members( Foo )
		std.io.println( "{}", std.refl.annotation( m, Rename ).name )
	next
	return 0
endfunction
