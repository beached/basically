' EXPECT: error The assignment needs H( of Foo ) but has A
class Foo
	var x = 1
endclass

class Taken
endclass

customizable class H( of T )
endclass

customize H( of Foo ) as A
endcustomize

function Main( ) as Int32
	var d as H( of Foo )
	d = A( )
	_ = d
	return 0
endfunction
