' EXPECT: error An @annotation in a CLASS must be followed by a member declaration
class Foo
	var x = 1
	@42
endclass

function Main( ) as Int32
	return 0
endfunction
