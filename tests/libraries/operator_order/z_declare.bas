namespace operator_order
	class V
		var x = 3
	endclass
endnamespace

operator dot( lhs as operator_order.V, rhs as operator_order.V ) precedence 3 as Int64
	return lhs.x * rhs.x
endoperator

operator flip( value as operator_order.V ) as Int64
	return -value.x
endoperator
