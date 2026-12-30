' EXPECT: error Foo has no member z
class Foo
	var x = 1
endclass

customizable class H( of T )
endclass

customize H( of Foo )
	var z
endcustomize

function Main( ) as Int32
	return 0
endfunction
