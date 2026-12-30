namespace operator_order
	function sum( ) as Int64
		var a = operator_order.V( )
		' Both are declared in z_declare.bas
		return a dot a + flip a
	endfunction
endnamespace
