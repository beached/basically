' EXPECT: exit 0
' OUTPUT: 7 6 3
namespace n
	private function h( ) as Int64
		return 3
	endfunction

	private class K
		const c = 4
	endclass

	private alias A = K

	function same( ) as Int64
		var k as A
		_ = k
		return h( ) + K.c
	endfunction

	namespace inner
		function nested( ) as Int64
			return h( ) + n.h( )
		endfunction
	endnamespace
endnamespace

' A namespace that is opened again is the same one
namespace n
	function reopened( ) as Int64
		return h( )
	endfunction
endnamespace

function Main( _ as String[] ) as Int32
	std.io.dumpln( " ", n.same( ), n.inner.nested( ), n.reopened( ) )
	return 0
endfunction
