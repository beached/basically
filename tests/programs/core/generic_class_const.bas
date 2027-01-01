' EXPECT: exit 0
' OUTPUT: 3 5 true false
' OUTPUT: name box
' OUTPUT: when yes no
' A const of a generic class, or of a customization point, read as
' Class( of Type ).name
customizable class Point( of T )
	const limit = 3
	const allowed = false
	const label = "box"
endclass

class Open
endclass

class Closed
endclass

customize Point( of Open )
	const limit = 5
	const allowed = true
endcustomize

function Allows( T as Type const ) as String
	when Point( of T ).allowed then
		return "yes"
	else
		return "no"
	endwhen
endfunction

function Main( ) as Int32
	std.io.println( "{} {} {} {}", Point( of Closed ).limit, Point( of Open ).limit, Point( of Open ).allowed, Point( of Closed ).allowed )
	var name = Point( of Closed ).label
	std.io.println( "name {}", name )
	std.io.println( "when {} {}", Allows( Open ), Allows( Closed ) )
	return 0
endfunction
