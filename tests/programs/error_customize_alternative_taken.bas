' EXPECT: error Taken is already declared
class Foo
	var x = 1
endclass

class Taken
endclass

customizable class H( of T )
endclass

customize H( of Foo ) as Taken
endcustomize

function Main( ) as Int32
	return 0
endfunction
