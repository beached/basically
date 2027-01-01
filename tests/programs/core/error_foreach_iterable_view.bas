' EXPECT: error Cannot change data while view foreach group 1 is active
class Walk
	var items as View( of Int64[] )
	var at = 0

	function Walk( i as View( of Int64[] ) )
		items = i
	endfunction

	function has_more( ) as Boolean
		return at < items.size( )
	endfunction

	function pull( ) as Int64
		at = at + 1
		return items[at - 1]
	endfunction
endclass

function Main( )
	var data = { 1, 2 }
	foreach x in Walk( data.view( ) )
		data.append( x )
	next
endfunction
