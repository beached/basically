' EXPECT: error To name a member of the type, write MEMBER and its name
class Foo
	var x = 1
endclass

customizable class H( of T )
endclass

customize H( of Foo )
	var x
endcustomize

function Main( ) as Int32
	return 0
endfunction
