' EXPECT: error std.refl.annotation: more than one @AltName annotation found
class AltName
	var name as String
	function AltName( name as String )
		self.name = name
	endfunction
endclass

class Foo
	@AltName( "a" ) @AltName( "b" )
	var x = 1
endclass

function Main( ) as Int32
	foreach m in std.refl.members( Foo )
		std.io.println( "{}", std.refl.annotation( m, AltName ).name )
	next
	return 0
endfunction
