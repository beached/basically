' EXPECT: exit 0
' OUTPUT: inner!
' OUTPUT: abcd
' OUTPUT: ab\éab
' OUTPUT: folded
' OUTPUT: app 1.0
' String CONSTs built from literals, other String CONSTs and +, at the top
' level, in a namespace and in a function
namespace app
	const name = "app"
endnamespace

const joined = "ab" + "cd"
const prefix = "ab"
const mixed = prefix + "\\" + ( "é" + prefix )
const title = app.name + " 1.0"

function Main( args as String[] ) as Int32
	const local = "inner"
	std.io.Print( local + "!" )
	std.io.Print( joined )
	std.io.Print( mixed )
	const both = prefix + "x"
	if both = "abx" then
		std.io.Print( "folded" )
	endif
	std.io.Print( title )
	return 0
endfunction
