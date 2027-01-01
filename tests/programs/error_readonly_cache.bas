' EXPECT: error A member variable cannot be both cache and readonly
class Bad
	private cache readonly var x = 0
endclass

function Main( ) as Int32
	return 0
endfunction
