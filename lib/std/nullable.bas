' PROVIDES: std.Nullable
' import std.nullable: std.Nullable, for types that hold a value or nothing

namespace std
	' A type is nullable when it has a block, which
	' std.refl.is_customized( std.Nullable( of T ) ) asks
	customizable class Nullable( of T )
		' The type of the value
		alias Value
		function has_value( readonly from as T ) as Boolean
		' A copy of the value.  Without one, a precondition violation
		function get_value( readonly from as T ) as Value
		function construct_value( readonly value as Value ) as T
		function construct_empty( ) as T
	endclass

	customize( of V ) std.Nullable( of Optional( of V ) )
		alias Value = V

		function has_value( readonly from as Optional( of V ) ) as Boolean
			return from.has_value( )
		endfunction

		function get_value( readonly from as Optional( of V ) ) as V
			return from.value( )
		endfunction

		function construct_value( readonly value as V ) as Optional( of V )
			return Optional( of V )( value )
		endfunction

		function construct_empty( ) as Optional( of V )
			return Optional( of V )( )
		endfunction
	endcustomize
endnamespace
