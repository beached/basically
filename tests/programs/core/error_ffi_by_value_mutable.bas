' EXPECT: error declare function fill: byvalue applies to a read-only class parameter of a lib function, not value
' C changing a copy would change nothing, so a MUTABLE class is passed as a pointer
class Pair layout c
	var a as Int32
	var b as Int32
endclass

declare function fill lib "c" ( value as Pair mutable byvalue )

function Main( args as String[] ) as Int32
	return 0
endfunction
