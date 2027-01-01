' ----------------------------------------------------------------------------
' Iteration
' ----------------------------------------------------------------------------

namespace std
	' How foreach takes the elements of a T: while has_more( group ) gives true,
	' pull( group ) gives the next one.  pull( ) does not need has_more( ) first,
	' but calling it when has_more( ) would give false is an error.  Each loop makes one object of the block,
	' so a block can keep where it is in a var.  A type of your own needs only
	' has_more( ) and pull( ), and no block
	customizable class Iterable( of T )
		alias Item = std.refl.typeof( std.refl.value( T ).pull( ) )

		function has_more( from as T mutable ) as Boolean
			return from.has_more( )
		endfunction

		function pull( from as T mutable ) as Item
			return from.pull( )
		endfunction
	endclass
endnamespace
