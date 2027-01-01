' EXPECT: error A is already declared
class Foo
	var x = 1
endclass

class Taken
endclass

customizable class H( of T )
endclass

customize H( of Foo ) as A
endcustomize

customize H( of Foo ) as A
endcustomize

function Main( ) as Int32
	return 0
endfunction
