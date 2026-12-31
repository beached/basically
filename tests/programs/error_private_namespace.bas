' EXPECT: error a.h is PRIVATE to namespace a
namespace a
	private function h( )
	endfunction
endnamespace

namespace ab
	function g( )
		a.h( )
	endfunction
endnamespace

function Main( _ as String[] ) as Int32
	ab.g( )
	return 0
endfunction
