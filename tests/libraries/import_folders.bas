' EXPECT: exit 0
' OUTPUT: 5 2 3 chirp blub
' OUTPUT: 105
import zoo
import zoo.birds

' A program can add to the namespace of a library
namespace animals
	function many( ) as Int64
		return limbs( ) + 100
	endfunction
endnamespace

function Main( _ as String[] ) as Int32
	std.io.dumpln( " ", animals.limbs( ), animals.legs( ), animals.fins( ), animals.bird( ), animals.fish( ) )
	std.io.println( animals.many( ) )
	return 0
endfunction
