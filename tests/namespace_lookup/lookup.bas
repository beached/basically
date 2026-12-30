' A standard library looks up a name by itself as user code does: in the
' namespace it is used in, then in each one around that, and last outside them

namespace std.lookup

	function who( ) as String
		return "outer"
	endfunction

	' Has the name of a global of the prelude
	function min( of T )( a as T, b as T ) as String
		return "own min"
	endfunction

	declare function process_id lib "c" alias "getpid" ( ) as Int32

	unsafe function has_process_id( ) as Boolean
		return process_id( ) > 0 as Int32
	endfunction

	function neighbour( ) as String
		return who( )
	endfunction

	function before_global( ) as String
		return min( 1, 2 )
	endfunction

	function child( ) as String
		return inner.who( )
	endfunction

	function local( ) as String
		var who = "local"
		return who
	endfunction

	namespace inner

		function who( ) as String
			return "inner"
		endfunction

		function nearest( ) as String
			return who( )
		endfunction

		function around( ) as String
			return neighbour( )
		endfunction

	endnamespace

endnamespace
