' PROVIDES: std.Tuple
' import std.tuple: values of any types, each known by its position

namespace std
	' A value of each of Ts, in order.  Make one with all of them,
	' std.Tuple( of Int64, String )( 1, "a" ).  t[0] is the first, where the
	' index is a constant, as each has its own type.  Reading one gives a copy
	class Tuple( of ...Ts )
		var items as ...Ts

		' Element I, which has to be a constant
		function get( I as Int64 const )
			if std.refl.can_evaluate( I ) then
				return self[I]
			else
				std.compile_error( "The index of a std.Tuple element has to be a constant, as each has its own type" )
			endif
		endfunction

		function set( I as Int64 const, value )
			if std.refl.can_evaluate( I ) then
				self[I] = value
			else
				std.compile_error( "The index of a std.Tuple element has to be a constant, as each has its own type" )
			endif
		endfunction

		' The elements in order, such as (1, a)
		operator as String
			var text = "("
			var first = true
			foreach item in items
				if not first then
					text.append( ", " )
				endif
				first = false
				text.append( std.format( "{}", item ) )
			next
			text.append( ")" )
			return text
		endoperator

		' How many there are
		function size( ) as Int64
			return items.size( )
		endfunction
	endclass
endnamespace
