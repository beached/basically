' EXPECT: exit 0
' OUTPUT: true true false false false
' OUTPUT: nullable plain

' A point whose members are all required exists only for types with a block,
' and std.refl.is_customized answers for the others without making one
customizable class Maybe( of T )
	alias Value
	function has_value( readonly from as T ) as Boolean
endclass

customize( of V ) Maybe( of Optional( of V ) )
	alias Value = V

	function has_value( readonly from as Optional( of V ) ) as Boolean
		return from.has_value( )
	endfunction
endcustomize

class Plain
endclass

customize Maybe( of Plain )
	alias Value = Int64

	function has_value( readonly _ as Plain ) as Boolean
		return false
	endfunction
endcustomize

function describe( readonly value ) as String
	when std.refl.is_customized( Maybe( of std.refl.typeof( value ) ) ) then
		return "nullable"
	else
		return "plain"
	endwhen
endfunction

function Main( ) as Int32
	std.io.dumpln( " ", std.refl.is_customized( Maybe( of Optional( of Int64 ) ) ),
	               std.refl.is_customized( Maybe( of Plain ) ),
	               std.refl.is_customized( Maybe( of Int64 ) ),
	               std.refl.is_customized( Maybe( of String ) ),
	               std.refl.is_customized( Maybe( of Int64[] ) ) )
	std.io.dumpln( " ", describe( Optional( of Int64 )( 5 ) ), describe( 7 ) )
	return 0
endfunction
