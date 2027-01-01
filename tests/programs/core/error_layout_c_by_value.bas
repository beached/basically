' EXPECT: error declare function abs: byvalue applies to a layout c class, not the Int32 value
' Numbers are always passed by value, so BYVALUE is only for classes
declare function abs lib "c" ( value as Int32 byvalue ) as Int32

function Main( args as String[] ) as Int32
	return 0
endfunction
