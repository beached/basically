' EXPECT: exit 0
' An operator can be used above its declaration.  A definition without a
' precedence takes that of a later one
class V
	var x = 3
endclass

class W
	var x = 5
endclass

function Main( ) as Int32
	var a = V( )
	var b = W( )
	if a dot a + 1 <> 10 then
		return 1
	endif
	if 2 * b dot b <> 50 then
		return 2
	endif
	return 0
endfunction

operator dot( lhs as V, rhs as V ) as Int64
	return lhs.x * rhs.x
endoperator

operator dot( lhs as W, rhs as W ) precedence 2 as Int64
	return lhs.x * rhs.x
endoperator
