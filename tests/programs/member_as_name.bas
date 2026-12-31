' EXPECT: exit 0
' OUTPUT: 3 4
' member is only a keyword at the start of a member line, so it can be a name
class Foo
	var member = 3
endclass

customizable class H( of T )
endclass

customize H( of Foo )
	member member
endcustomize

function Main( ) as Int32
	var foo as Foo
	var member = 4
	std.io.println( "{} {}", foo.member, member )
	return 0
endfunction
