' EXPECT: exit 0
' OUTPUT: /' not a comment '/
' OUTPUT: 42

/'
  A multi-line block comment
  before the program starts.
  Quotes "unclosed and ' line comments and REM are ignored here.
'/

/' Nested: /' level 2 /' level 3 '/'/ still level 1 '/

/''/ function /' inline '/ Add( a as Int64, /' param '/ b as Int64 ) as Int64
	' /' not a block comment
	rem /' also not a block comment
	return a +/' touching operator '/b
endfunction

function Main( ) as Int32
	var s = "/' not a comment '/"
	std.io.println( s )

	var x = 10 /'
	  multi-line inline comment
	'/ + 5

	var y = 20/'empty'/ /'a'/ / 2
	var z = 10 + \
	/' after continuation '/ 7

	/' standalone block comment between statements '/
	var total = Add( x, y ) + z
	std.io.println( total )
	return 0
endfunction /' trailing block comment '/
