' EXPECT: error non-copyable class (Holder) and cannot be passed BYVALUE
class Holder layout c
	private var raw as Handle
endclass

export unsafe function take_holder( h as Holder byvalue ) as Int32
	return 0
endfunction

function Main( )
	return 0
endfunction
